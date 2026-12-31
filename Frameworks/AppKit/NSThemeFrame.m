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
#import <AppKit/NSWindow+ToolbarStyle.h>
#import <AppKit/NSWindow-Private.h>
#import <AppKit/NSWindowTabGroup.h>
#import <AppKit/NSTitlebarAccessoryViewController.h>
#import <AppKit/NSView+AutoLayout.h>
#import <AppKit/NSParagraphStyle.h>
#import <AppKit/NSScreen.h>
#import <AppKit/NSGraphics.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSControl.h>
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

@interface NSThemeFrame (EdenJoinedTitlebar)
- (BOOL)_edenUsesJoinedTitlebar;
- (void)_edenSyncJoinedTitlebarOverlay;
- (int)_controlButtonAtPoint:(NSPoint)pt;
- (NSRect)_titleBarRect;
- (void)_edenDrawTitlebarChromeInContext:(O2Context *)context
                                  family:(CUIHarmonyThemeFamily)family
                                 appCode:(CUIHarmonyAppearance)appCode
                                  accent:(CUIHarmonyAccent)accent
                           titleFontSize:(double)titleFontSize
                                  joined:(BOOL)joined;
@end

#import <os/lock.h>
#import <AppKit/NSGraphicsContext.h>

#define NSTHEMEFRAME_CACHE_CAP 4

typedef struct _NSThemeFrameCachedTheme {
    BOOL valid;
    uint32_t themeGen;
    uint64_t lastUse;
    char themeId[CUI_HARMONY_THEME_ID_MAX];
    CUIHarmonyAppearance appCode;
    CUIHarmonyAccent accent;
    BOOL glossyControls;
    BOOL classicWindowStyle;
    double winRadius;
    double titleFontSize;
    double borderW;
    double tbR, tbG, tbB, tbA;
    double tbBotR, tbBotG, tbBotB, tbBotA;
    double tbSepR, tbSepG, tbSepB, tbSepA;
    double sepR, sepG, sepB, sepA;
    double labelR, labelG, labelB, labelA;
    double secLabelR, secLabelG, secLabelB, secLabelA;
    double ctlFill[3][3];
    double ctlStroke[3][3];
} _NSThemeFrameCachedTheme;

static _NSThemeFrameCachedTheme _nsThemeFrameGetCachedTheme(CUIHarmonyAppearance appCode,
                                                            CUIHarmonyAccent accent);

@interface _EdenTitlebarOverlayView : NSView
@end

@implementation _EdenTitlebarOverlayView

- (BOOL)isOpaque {
    return NO;
}

- (NSView *)hitTest:(NSPoint)point {
    NSView *sv = [self superview];
    if (![sv isKindOfClass:[NSThemeFrame class]] || !NSPointInRect(point, [self frame])) {
        return nil;
    }
    NSThemeFrame *tf = (NSThemeFrame *)sv;
    if (![tf _edenUsesJoinedTitlebar]) {
        return nil;
    }
    /* Window traffic lights always win over app content. */
    if ([tf _controlButtonAtPoint:point] != 0) {
        return tf;
    }
    /* Pass clicks on any app view in the joined titlebar (controls, text views, image views,
     * custom NSView subclasses) through to the app; claim empty titlebar background (contentView
     * itself or nil) for native window dragging. */
    NSView *contentView = [[tf window] contentView];
    if (contentView != nil) {
        NSView *hit = [contentView hitTest:point];
        if (hit != nil && hit != contentView) {
            return nil;
        }
    }
    return tf;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSView *sv = [self superview];
    if (![sv isKindOfClass:[NSThemeFrame class]])
        return;
    NSThemeFrame *tf = (NSThemeFrame *)sv;
    if (![tf _edenUsesJoinedTitlebar])
        return;

    NSWindow *window = [tf window];
    NSGraphicsContext *gc = [NSGraphicsContext currentContext];
    if (gc == nil)
        gc = [window graphicsContext];
    O2Context *context = [gc graphicsPort];
    if (context == NULL)
        return;

    NSAppearance *effApp = [window effectiveAppearance];
    CUIHarmonyThemeFamily family = (CUIHarmonyThemeFamily)[NSAppearance _harmonyThemeFamily];
    CUIHarmonyAppearance appCode = effApp
        ? (CUIHarmonyAppearance)[effApp _harmonyAppearanceCode]
        : CUIHarmonyAppearanceLight;
    CUIHarmonyAccent accent = (CUIHarmonyAccent)[NSAppearance _harmonyAccent];
    double titleFontSize = _nsThemeFrameGetCachedTheme(appCode, accent).titleFontSize;

    O2ContextSaveGState(context);
    O2ContextTranslateCTM(context, -NSMinX([self frame]), -NSMinY([self frame]));
    [tf _edenDrawTitlebarChromeInContext:context
                                  family:family
                                 appCode:appCode
                                  accent:accent
                           titleFontSize:titleFontSize
                                  joined:YES];
    O2ContextRestoreGState(context);
}

@end

@interface NSWindow (EdenThemeMovePrivate)
- (void)requestMove:(NSEvent *)event;
@end

@implementation NSThemeFrame

// ABI-preserved constants; dynamic Harmony metrics are queried from CoreUI at draw time.
extern const float NSWindowTitleHeight;
const float NSWindowTitleHeight = HM_CSD_TITLEBAR_HEIGHT_PT;
extern const float NSWindowEdgePad;
const float NSWindowEdgePad = 2;
extern const float NSWindowCornerRadius;
const float NSWindowCornerRadius = HM_CORNER_RADIUS_WINDOW_PT;
extern const float NSWindowControlDiameter;
const float NSWindowControlDiameter = 14;
extern const float NSWindowControlSpacing;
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

static os_unfair_lock sThemeFrameCacheLock = OS_UNFAIR_LOCK_INIT;
static _NSThemeFrameCachedTheme sThemeFrameCache[NSTHEMEFRAME_CACHE_CAP];
static uint64_t sThemeFrameCacheTick = 0;

static _NSThemeFrameCachedTheme _nsThemeFrameGetCachedTheme(CUIHarmonyAppearance appCode,
                                                            CUIHarmonyAccent accent) {
    NSString *tidObj = [NSAppearance _harmonyThemeId];
    const char *tid = (tidObj != nil) ? [tidObj UTF8String] : "modern";
    if (!tid || tid[0] == '\0')
        tid = "modern";
    uint32_t gen = [NSAppearance _harmonyThemeGeneration];

    os_unfair_lock_lock(&sThemeFrameCacheLock);
    int lruIdx = 0;
    uint64_t minTick = UINT64_MAX;
    for (int i = 0; i < NSTHEMEFRAME_CACHE_CAP; i++) {
        if (sThemeFrameCache[i].valid && sThemeFrameCache[i].themeGen == gen &&
            sThemeFrameCache[i].appCode == appCode && sThemeFrameCache[i].accent == accent &&
            strcmp(sThemeFrameCache[i].themeId, tid) == 0) {
            sThemeFrameCache[i].lastUse = ++sThemeFrameCacheTick;
            _NSThemeFrameCachedTheme hit = sThemeFrameCache[i];
            os_unfair_lock_unlock(&sThemeFrameCacheLock);
            return hit;
        }
        if (!sThemeFrameCache[i].valid) {
            lruIdx = i;
            minTick = 0;
        } else if (sThemeFrameCache[i].lastUse < minTick) {
            minTick = sThemeFrameCache[i].lastUse;
            lruIdx = i;
        }
    }

    _NSThemeFrameCachedTheme c;
    memset(&c, 0, sizeof(c));
    c.valid = YES;
    c.themeGen = gen;
    c.lastUse = ++sThemeFrameCacheTick;
    snprintf(c.themeId, sizeof(c.themeId), "%s", tid);
    c.appCode = appCode;
    c.accent = accent;
    c.winRadius = NSWindowCornerRadius;
    c.titleFontSize = 13.0;
    c.borderW = 1.0;
    c.tbR = 0.94; c.tbG = 0.94; c.tbB = 0.93; c.tbA = 1.0;
    c.tbBotR = 0.90; c.tbBotG = 0.90; c.tbBotB = 0.89; c.tbBotA = 1.0;
    c.tbSepR = 0.0; c.tbSepG = 0.0; c.tbSepB = 0.0; c.tbSepA = 0.14;
    c.sepR = 0.0; c.sepG = 0.0; c.sepB = 0.0; c.sepA = 0.14;
    c.labelR = 0.1; c.labelG = 0.1; c.labelB = 0.1; c.labelA = 1.0;
    c.secLabelR = 0.3; c.secLabelG = 0.3; c.secLabelB = 0.3; c.secLabelA = 1.0;

    char styleVal[32] = {0};
    if (CUIHarmonyThemeGetStyleForId(tid, "window.controls", styleVal, sizeof(styleVal))) {
        c.glossyControls = (strcmp(styleVal, "glossy") == 0);
    }
    if (CUIHarmonyThemeGetStyleForId(tid, "window.style", styleVal, sizeof(styleVal))) {
        c.classicWindowStyle = (strcmp(styleVal, "classic") == 0);
    }
    CUIHarmonyThemeGetMetricForId(tid, "windowCornerRadius", &c.winRadius);
    CUIHarmonyThemeGetMetricForId(tid, "titlebarFontSize", &c.titleFontSize);
    CUIHarmonyThemeGetMetricForId(tid, "borderWidth", &c.borderW);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "titlebarBackgroundColor",
                                  &c.tbR, &c.tbG, &c.tbB, &c.tbA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "titlebarBottomColor",
                                  &c.tbBotR, &c.tbBotG, &c.tbBotB, &c.tbBotA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowTitlebarSeparatorColor",
                                  &c.tbSepR, &c.tbSepG, &c.tbSepB, &c.tbSepA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "separatorColor",
                                  &c.sepR, &c.sepG, &c.sepB, &c.sepA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "labelColor",
                                  &c.labelR, &c.labelG, &c.labelB, &c.labelA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "secondaryLabelColor",
                                  &c.secLabelR, &c.secLabelG, &c.secLabelB, &c.secLabelA);
    double dummyA = 1.0;
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowControlCloseFill",
                                  &c.ctlFill[0][0], &c.ctlFill[0][1], &c.ctlFill[0][2], &dummyA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowControlCloseStroke",
                                  &c.ctlStroke[0][0], &c.ctlStroke[0][1], &c.ctlStroke[0][2], &dummyA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowControlMinimizeFill",
                                  &c.ctlFill[1][0], &c.ctlFill[1][1], &c.ctlFill[1][2], &dummyA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowControlMinimizeStroke",
                                  &c.ctlStroke[1][0], &c.ctlStroke[1][1], &c.ctlStroke[1][2], &dummyA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowControlZoomFill",
                                  &c.ctlFill[2][0], &c.ctlFill[2][1], &c.ctlFill[2][2], &dummyA);
    CUIHarmonyThemeCopyColorForId(tid, appCode, accent, "windowControlZoomStroke",
                                  &c.ctlStroke[2][0], &c.ctlStroke[2][1], &c.ctlStroke[2][2], &dummyA);

    sThemeFrameCache[lruIdx] = c;
    os_unfair_lock_unlock(&sThemeFrameCacheLock);
    return c;
}

static void _drawHarmonyWindowControl(O2Context *ctx,
                                      CGRect rect,
                                      int kind, /* 0=close, 1=minimize, 2=zoom */
                                      BOOL hovered,
                                      BOOL pressed,
                                      BOOL keyWindow,
                                      const _NSThemeFrameCachedTheme *ct) {
    BOOL dark = (ct->appCode == CUIHarmonyAppearanceDark ||
                 ct->appCode == CUIHarmonyAppearanceHighContrastDark);
    BOOL glossy = ct->glossyControls;

    /* Active orb fill/stroke read from cached theme tokens; unfocused orbs stay grey. */
    CGFloat fr, fg, fb, er, eg, eb, gr, gg, gb;
    if (keyWindow) {
        int idx = (kind >= 0 && kind <= 2) ? kind : 2;
        fr = (CGFloat)ct->ctlFill[idx][0];
        fg = (CGFloat)ct->ctlFill[idx][1];
        fb = (CGFloat)ct->ctlFill[idx][2];
        er = (CGFloat)ct->ctlStroke[idx][0];
        eg = (CGFloat)ct->ctlStroke[idx][1];
        eb = (CGFloat)ct->ctlStroke[idx][2];
        if (idx == 0) {
            gr = 0x4D / 255.0; gg = 0.0; gb = 0.0;
        } else if (idx == 1) {
            gr = 0x99 / 255.0; gg = 0x57 / 255.0; gb = 0.0;
        } else {
            gr = 0.0; gg = 0x65 / 255.0; gb = 0.0;
        }
        if (hovered) {
            fr = fr + (1.0 - fr) * 0.06;
            fg = fg + (1.0 - fg) * 0.06;
            fb = fb + (1.0 - fb) * 0.06;
        }
        if (pressed) {
            fr *= 0.78; fg *= 0.78; fb *= 0.78;
            er *= 0.78; eg *= 0.78; eb *= 0.78;
        }
    } else {
        if (dark) {
            fr = 0x52 / 255.0; fg = 0x52 / 255.0; fb = 0x56 / 255.0;
            er = 0x6E / 255.0; eg = 0x6E / 255.0; eb = 0x74 / 255.0;
            gr = 0x8C / 255.0; gg = 0x8C / 255.0; gb = 0x92 / 255.0;
        } else {
            fr = 0xD0 / 255.0; fg = 0xD0 / 255.0; fb = 0xD2 / 255.0;
            er = 0xB0 / 255.0; eg = 0xB0 / 255.0; eb = 0xB4 / 255.0;
            gr = 0x6E / 255.0; gg = 0x6E / 255.0; gb = 0x72 / 255.0;
        }
        if (hovered) {
            if (dark) {
                fr = 0x60 / 255.0; fg = 0x60 / 255.0; fb = 0x66 / 255.0;
                er = 0x7C / 255.0; eg = 0x7C / 255.0; eb = 0x84 / 255.0;
            } else {
                fr = 0xDC / 255.0; fg = 0xDC / 255.0; fb = 0xDE / 255.0;
                er = 0xB8 / 255.0; eg = 0xB8 / 255.0; eb = 0xBC / 255.0;
            }
        }
        if (pressed) {
            fr *= 0.82; fg *= 0.82; fb *= 0.82;
        }
    }

    /* 16x16pt hit box contains a 12pt circle centered like macOS. */
    CGRect circle = CGRectInset(rect, 2.0, 2.0);
    CGFloat radius = fmin(circle.size.width, circle.size.height) * 0.5;

    O2ContextSaveGState(ctx);
    O2ContextBeginPath(ctx);
    _harmonyAddRoundedRect(ctx, circle, radius);
    O2ContextSetRGBFillColor(ctx, fr, fg, fb, 1.0);
    O2ContextFillPath(ctx);

    if (glossy && keyWindow) {
        /* Upper specular crescent + lower translucent glass bounce (Mavericks Aqua gel). */
        CGRect topSpec = CGRectMake(circle.origin.x + circle.size.width * 0.22,
                                    circle.origin.y + circle.size.height * 0.58,
                                    circle.size.width * 0.56,
                                    circle.size.height * 0.28);
        O2ContextBeginPath(ctx);
        _harmonyAddRoundedRect(ctx, topSpec, topSpec.size.height * 0.5);
        O2ContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 0.72);
        O2ContextFillPath(ctx);

        CGRect botGlow = CGRectMake(circle.origin.x + circle.size.width * 0.20,
                                    circle.origin.y + circle.size.height * 0.12,
                                    circle.size.width * 0.60,
                                    circle.size.height * 0.28);
        O2ContextBeginPath(ctx);
        _harmonyAddRoundedRect(ctx, botGlow, botGlow.size.height * 0.5);
        O2ContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 0.36);
        O2ContextFillPath(ctx);
    }

    /* 1px darker outer rim */
    O2ContextBeginPath(ctx);
    _harmonyAddRoundedRect(ctx, CGRectInset(circle, 0.35, 0.35), fmax(0.5, radius - 0.35));
    O2ContextSetLineWidth(ctx, 0.8);
    O2ContextSetRGBStrokeColor(ctx, er, eg, eb, 1.0);
    O2ContextStrokePath(ctx);

    /* Hover/pressed glyphs (x, -, +), dark tint inside the colored orb */
    if (hovered || pressed) {
        CGFloat cx = CGRectGetMidX(rect);
        CGFloat cy = CGRectGetMidY(rect);
        O2ContextSetRGBStrokeColor(ctx, gr, gg, gb, 0.92);
        O2ContextSetLineWidth(ctx, 1.3);
        O2ContextSetLineCap(ctx, kO2LineCapRound);
        if (kind == 0) {
            CGFloat d = 2.35;
            O2ContextBeginPath(ctx);
            O2ContextMoveToPoint(ctx, cx - d, cy - d);
            O2ContextAddLineToPoint(ctx, cx + d, cy + d);
            O2ContextMoveToPoint(ctx, cx + d, cy - d);
            O2ContextAddLineToPoint(ctx, cx - d, cy + d);
            O2ContextStrokePath(ctx);
        } else if (kind == 1) {
            CGFloat d = 2.9;
            O2ContextBeginPath(ctx);
            O2ContextMoveToPoint(ctx, cx - d, cy);
            O2ContextAddLineToPoint(ctx, cx + d, cy);
            O2ContextStrokePath(ctx);
        } else {
            CGFloat d = 2.65;
            O2ContextBeginPath(ctx);
            O2ContextMoveToPoint(ctx, cx - d, cy);
            O2ContextAddLineToPoint(ctx, cx + d, cy);
            O2ContextMoveToPoint(ctx, cx, cy - d);
            O2ContextAddLineToPoint(ctx, cx, cy + d);
            O2ContextStrokePath(ctx);
        }
    }
    O2ContextRestoreGState(ctx);
}
-(id)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    pointer = NSZeroPoint;
    return self;
}

-(BOOL)isOpaque {
   return ![[self window] _hasActiveBehindWindowVisualEffectView];
}

static const char kEdenThemeFrameControlHoverKey = 0;
static const char kEdenThemeFrameControlPressedKey = 0;
static const char kEdenThemeFrameTitlebarOverlayKey = 0;

-(NSRect)_titleBarRect {
    if (([[self window] styleMask] & NSTitledWindowMask) == 0)
        return NSZeroRect;
    CGFloat h = NSHeight(_frame);
    CGFloat th = (h < NSWindowTitleHeight) ? h : NSWindowTitleHeight;
    return NSMakeRect(0, h - th, NSWidth(_frame), th);
}

-(int)_controlButtonAtPoint:(NSPoint)pt {
    if (([[self window] styleMask] & NSTitledWindowMask) == 0)
        return 0;
    [self _updateWindowControlRects];
    if (NSPointInRect(pt, _closeButtonRect))
        return 1;
    if (NSPointInRect(pt, _miniButtonRect))
        return 2;
    if (NSPointInRect(pt, _zoomButtonRect))
        return 3;
    return 0;
}

-(BOOL)_edenUsesJoinedTitlebar {
    NSWindow *win = [self window];
    if (win == nil || ([win styleMask] & NSTitledWindowMask) == 0)
        return NO;
    if (([win styleMask] & NSWindowStyleMaskFullSizeContentView) == 0)
        return NO;
    return [win titlebarAppearsTransparent];
}

-(void)_edenSyncJoinedTitlebarOverlay {
    _EdenTitlebarOverlayView *overlay =
        objc_getAssociatedObject(self, &kEdenThemeFrameTitlebarOverlayKey);
    if (![self _edenUsesJoinedTitlebar]) {
        if (overlay != nil) {
            [overlay removeFromSuperview];
            objc_setAssociatedObject(self, &kEdenThemeFrameTitlebarOverlayKey, nil,
                                     OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
        return;
    }
    NSRect tbRect = [self _titleBarRect];
    if (overlay == nil) {
        overlay = [[[_EdenTitlebarOverlayView alloc] initWithFrame:tbRect] autorelease];
        objc_setAssociatedObject(self, &kEdenThemeFrameTitlebarOverlayKey, overlay,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [self addSubview:overlay];
    } else {
        if (!NSEqualRects([overlay frame], tbRect))
            [overlay setFrame:tbRect];
        if ([_subviews lastObject] != overlay) {
            [overlay retain];
            [overlay removeFromSuperview];
            [self addSubview:overlay];
            [overlay release];
        }
    }
    [overlay setNeedsDisplay:YES];
}

-(void)didAddSubview:(NSView *)subview {
    [super didAddSubview:subview];
    if (![subview isKindOfClass:[_EdenTitlebarOverlayView class]] && [self _edenUsesJoinedTitlebar]) {
        [self _edenSyncJoinedTitlebarOverlay];
    }
}

-(void)setNeedsDisplayInRect:(NSRect)invalidRect {
    [super setNeedsDisplayInRect:invalidRect];
    if ([self _edenUsesJoinedTitlebar]) {
        _EdenTitlebarOverlayView *overlay =
            objc_getAssociatedObject(self, &kEdenThemeFrameTitlebarOverlayKey);
        if (overlay != nil && NSIntersectsRect(invalidRect, [overlay frame])) {
            [overlay setNeedsDisplay:YES];
        }
    }
}

-(void)viewDidChangeEffectiveAppearance {
    [self setNeedsDisplay:YES];
    NSRect titleRect = [self _titleBarRect];
    if (!NSIsEmptyRect(titleRect))
        [self setNeedsDisplayInRect:titleRect];
    [self _edenSyncJoinedTitlebarOverlay];
}

-(NSView *)hitTest:(NSPoint)point {
    NSNumber *prevObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlHoverKey);
    int prevHover = (prevObj != nil) ? [prevObj intValue] : 0;

    pointer = point;
    int hoverBtn = [self _controlButtonAtPoint:pointer];
    if (hoverBtn != prevHover) {
        objc_setAssociatedObject(self, &kEdenThemeFrameControlHoverKey,
                                 [NSNumber numberWithInt:hoverBtn],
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

    _NSThemeFrameCachedTheme ct = _nsThemeFrameGetCachedTheme(appCode, accent);
    double winRadius = ct.winRadius;
    double titleFontSize = ct.titleFontSize;
    double borderW = ct.borderW;
    double tbR = ct.tbR, tbG = ct.tbG, tbB = ct.tbB, tbA = ct.tbA;
    double tbBotR = ct.tbBotR, tbBotG = ct.tbBotG, tbBotB = ct.tbBotB, tbBotA = ct.tbBotA;
    double sepR = ct.sepR, sepG = ct.sepG, sepB = ct.sepB, sepA = ct.sepA;
    double tbSepR = ct.tbSepR, tbSepG = ct.tbSepG, tbSepB = ct.tbSepB, tbSepA = ct.tbSepA;
    (void)tbBotA;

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

    if(([[self window] styleMask] & NSTitledWindowMask) == 0)
        return;

    if([[self window] isSheet])
        bounds.size.height += cheatSheet;

    NSRect titleBarRect = NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                     _frame.size.width, NSWindowTitleHeight);

    BOOL joinedTitlebar = [self _edenUsesJoinedTitlebar];
    BOOL drawTitleSep = ([window titlebarSeparatorStyle] != NSTitlebarSeparatorStyleNone);

    if (!joinedTitlebar) {
    if (hasBackdrop) {
        /* Translucent titlebar strip for opt-in backdrop-enabled windows */
        O2ContextSetRGBFillColor(_context, tbR, tbG, tbB, 0.24);
        O2ContextFillRect(_context, titleBarRect);
        if (drawTitleSep) {
            O2ContextSetRGBFillColor(_context, sepR, sepG, sepB, sepA);
            O2ContextFillRect(_context, NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                                   _frame.size.width, (CGFloat)fmax(borderW, 1.0)));
        }
    } else {
        NSScreen *scr = [window screen];
        if (scr == nil)
            scr = [NSScreen mainScreen];
        NSRect scrFrame = (scr != nil) ? [scr frame] : NSZeroRect;
        NSUInteger styleMask = [window styleMask];
        BOOL roundCorners = hm_window_should_round_corners(
            (styleMask & NSTitledWindowMask) != 0,
            (styleMask & NSTitledWindowMask) == 0,
            (int32_t)[window level],
            (double)_frame.size.width,
            (double)_frame.size.height,
            (double)scrFrame.size.width,
            (double)scrFrame.size.height) != 0;

        if (roundCorners) {
            /* Clear titlebar strip first so pixels outside the rounded top corners
             * remain premultiplied 0x00000000 (transparent) over the wallpaper. */
            O2ContextClearRect(_context, titleBarRect);
            O2ContextSaveGState(_context);
            O2ContextBeginPath(_context);
            _harmonyAddRoundedRect(_context, _frame, (CGFloat)winRadius);
            O2ContextClip(_context);
        }

        if (ct.classicWindowStyle) {
            /* Mavericks metallic grey linear vertical gradient + 1pt #F1F1F1 crown. */
            const int kBands = 16;
            CGFloat bandH = titleBarRect.size.height / (CGFloat)kBands;
            for (int b = 0; b < kBands; b++) {
                double t = (double)b / (double)(kBands - 1); /* 0 = top, 1 = bottom */
                CGFloat r = (CGFloat)(tbR + (tbBotR - tbR) * t);
                CGFloat g = (CGFloat)(tbG + (tbBotG - tbG) * t);
                CGFloat bl = (CGFloat)(tbB + (tbBotB - tbB) * t);
                CGFloat by = _frame.size.height - (CGFloat)(b + 1) * bandH;
                O2ContextSetRGBFillColor(_context, r, g, bl, 1.0);
                O2ContextFillRect(_context, NSMakeRect(0, by, _frame.size.width, bandH + 0.5));
            }
            BOOL dark = (appCode == CUIHarmonyAppearanceDark ||
                         appCode == CUIHarmonyAppearanceHighContrastDark);
            O2ContextSetRGBFillColor(_context, dark ? 1.0 : 241.0 / 255.0,
                                     dark ? 1.0 : 241.0 / 255.0, dark ? 1.0 : 241.0 / 255.0,
                                     dark ? 0.22 : 1.0);
            O2ContextFillRect(_context, NSMakeRect(0, _frame.size.height - 1.0,
                                                   _frame.size.width, 1.0));
        } else {
            O2ContextSetRGBFillColor(_context, tbR, tbG, tbB, tbA);
            O2ContextFillRect(_context, titleBarRect);
        }

        if (drawTitleSep) {
            O2ContextSetRGBFillColor(_context, tbSepR, tbSepG, tbSepB, tbSepA);
            O2ContextFillRect(_context, NSMakeRect(0, _frame.size.height - NSWindowTitleHeight,
                                                   _frame.size.width, (CGFloat)fmax(borderW, 1.0)));
        }

        if (roundCorners) {
            O2ContextRestoreGState(_context);
        }
    }

    [self _edenDrawTitlebarChromeInContext:_context
                                    family:family
                                   appCode:appCode
                                    accent:accent
                             titleFontSize:titleFontSize
                                    joined:NO];
    }
    [self _edenDrawTabBarInContext:_context];
}

-(void)_edenDrawTitlebarChromeInContext:(O2Context *)_context
                                 family:(CUIHarmonyThemeFamily)family
                                appCode:(CUIHarmonyAppearance)appCode
                                 accent:(CUIHarmonyAccent)accent
                          titleFontSize:(double)titleFontSize
                                 joined:(BOOL)joined {
    NSWindow *window = [self window];
    /* macOS Lion-Catalina traffic-light circles (red / yellow / green) */
    [self _updateWindowControlRects];
    controls = NSMakeRect(_closeButtonRect.origin.x, _closeButtonRect.origin.y,
                          3.0 * HM_CSD_CONTROL_SIZE_PT + 2.0 * HM_CSD_CONTROL_GAP_PT,
                          HM_CSD_CONTROL_SIZE_PT);

    BOOL keyWin = [window isKeyWindow];
    NSNumber *pressedObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlPressedKey);
    int pressedBtn = (pressedObj != nil) ? [pressedObj intValue] : 0;
    BOOL closeHover = NSPointInRect(pointer, _closeButtonRect);
    BOOL miniHover  = NSPointInRect(pointer, _miniButtonRect);
    BOOL zoomHover  = NSPointInRect(pointer, _zoomButtonRect);
    BOOL anyHover = closeHover || miniHover || zoomHover;

    _NSThemeFrameCachedTheme ct = _nsThemeFrameGetCachedTheme(appCode, accent);
    _drawHarmonyWindowControl(_context, _closeButtonRect, 0, anyHover,
                              pressedBtn == 1 && closeHover, keyWin, &ct);
    _drawHarmonyWindowControl(_context, _miniButtonRect,  1, anyHover,
                              pressedBtn == 2 && miniHover, keyWin, &ct);
    _drawHarmonyWindowControl(_context, _zoomButtonRect,  2, anyHover,
                              pressedBtn == 3 && zoomHover, keyWin, &ct);

    NSString *t = [window title];
    if(t != nil && [t length] > 0 && [window titleVisibility] != NSWindowTitleHidden) {
        double lr = keyWin ? ct.labelR : ct.secLabelR;
        double lg = keyWin ? ct.labelG : ct.secLabelG;
        double lb = keyWin ? ct.labelB : ct.secLabelB;
        double la = keyWin ? ct.labelA : ct.secLabelA;
        NSColor *titleColor = [NSColor colorWithSRGBRed:(CGFloat)lr green:(CGFloat)lg blue:(CGFloat)lb alpha:(CGFloat)la];
        NSFont *titleFont = joined
            ? [NSFont systemFontOfSize:(CGFloat)titleFontSize weight:NSFontWeightRegular]
            : [NSFont titleBarFontOfSize:(CGFloat)titleFontSize];
        NSDictionary *attrs = @{
            NSFontAttributeName : titleFont,
            NSForegroundColorAttributeName : titleColor
        };
        NSAttributedString *title = [[NSAttributedString alloc] initWithString:t attributes:attrs];
        NSSize size = [title size];
        CGFloat minLeft = NSMaxX(_zoomButtonRect) + HM_SPACING_SM_PT;
        CGFloat rightPad = HM_CSD_CONTROL_INSET_PT;
        CGFloat availW = fmax(0.0, _frame.size.width - minLeft - rightPad);
        if (availW > 0.0) {
            CGFloat drawX;
            CGFloat drawW;
            if (size.width <= availW) {
                CGFloat centeredX = floor((_frame.size.width - size.width) * 0.5);
                CGFloat maxLeft = _frame.size.width - rightPad - size.width;
                drawX = fmin(fmax(minLeft, centeredX), maxLeft);
                drawW = size.width;
            } else {
                drawX = minLeft;
                drawW = availW;
            }
            NSRect titleRect = NSMakeRect(
                drawX,
                floor(_frame.size.height - NSWindowTitleHeight * 0.5 - size.height * 0.5),
                drawW, size.height);
            [title _clipAndDrawInRect:titleRect truncatingTail:YES];
        }
        [title release];
    }
}

-(NSRect)_edenTabBarRect {
    if (([[self window] styleMask] & NSTitledWindowMask) == 0)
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

-(void)_edenLayoutTitlebarAccessories {
   NSWindow *win = [self window];
   if (win == nil)
      return;
   NSArray *controllers = [win titlebarAccessoryViewControllers];
   if ([controllers count] == 0)
      return;

   NSRect titleBar = [self _titleBarRect];
   if (NSIsEmptyRect(titleBar))
      return;

   CGFloat rightX = NSMaxX(titleBar);
   CGFloat leftX = NSMaxX(_zoomButtonRect) + 8.0;
   if (leftX < titleBar.origin.x + 8.0)
      leftX = titleBar.origin.x + 8.0;

   for (NSTitlebarAccessoryViewController *vc in controllers) {
      NSView *v = [vc view];
      if (v == nil)
         continue;
      if ([vc isHidden]) {
         if ([v superview] == self)
            [v removeFromSuperview];
         continue;
      }
      if ([v superview] != self)
         [self addSubview:v];

      CGFloat w = [v frame].size.width;
      if (w <= 0.0) {
         NSSize intr = [v intrinsicContentSize];
         if (intr.width > 0.0)
            w = intr.width;
      }
      if (w <= 0.0)
         w = 64.0;

      NSLayoutAttribute attr = [vc layoutAttribute];
      if (attr == NSLayoutAttributeRight || attr == NSLayoutAttributeTrailing) {
         rightX -= w;
         [v setFrame:NSMakeRect(rightX, titleBar.origin.y, w, titleBar.size.height)];
      } else if (attr == NSLayoutAttributeLeft || attr == NSLayoutAttributeLeading) {
         [v setFrame:NSMakeRect(leftX, titleBar.origin.y, w, titleBar.size.height)];
         leftX += w;
      }
      [v setNeedsLayout:YES];
      [v layoutSubtreeIfNeeded];
   }
}

-(void)resizeSubviewsWithOldSize:(NSSize)oldSize {
   NSToolbarView *toolbarView=nil;
   NSView *contentView=nil;
   NSView *winContentView=[[self window] contentView];

// tile the subviews, when/if we add titlebars and such do it here
   for(NSView *view in _subviews){
    if([view isKindOfClass:[_EdenTitlebarOverlayView class]])
     continue;
    if([view isKindOfClass:[NSToolbarView class]])
     toolbarView=(NSToolbarView *)view;
    else if(winContentView == nil || view == winContentView)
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
   [self _edenSyncJoinedTitlebarOverlay];
   [self _edenLayoutTitlebarAccessories];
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
    [self _edenSyncJoinedTitlebarOverlay];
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
    int hitBtn = [self _controlButtonAtPoint:pos];
    if (hitBtn != 0) {
        pointer = pos;
        objc_setAssociatedObject(self, &kEdenThemeFrameControlHoverKey,
                                 [NSNumber numberWithInt:hitBtn],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        objc_setAssociatedObject(self, &kEdenThemeFrameControlPressedKey,
                                 [NSNumber numberWithInt:hitBtn],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        NSRect titleRect = [self _titleBarRect];
        if (!NSIsEmptyRect(titleRect))
            [self setNeedsDisplayInRect:titleRect];
        return; // the controls act on release, see mouseUp:
    }
    if (pos.y > (NSMaxY(_frame) - top) ||
        ([self _edenUsesJoinedTitlebar] && NSPointInRect(pos, [self _titleBarRect]))) // in titlebar?
        [[self window] requestMove:event];
    else if([[self window] isMovableByWindowBackground])
        [[self window] requestMove:event];
}

-(void)mouseDragged:(NSEvent *)event {
    NSNumber *pressedObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlPressedKey);
    int pressedBtn = (pressedObj != nil) ? [pressedObj intValue] : 0;
    if (pressedBtn == 0)
        return;
    NSPoint pos = [event locationInWindow];
    pointer = pos;
    int hoverBtn = [self _controlButtonAtPoint:pos];
    NSNumber *prevObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlHoverKey);
    int prevHover = (prevObj != nil) ? [prevObj intValue] : 0;
    if (hoverBtn != prevHover) {
        objc_setAssociatedObject(self, &kEdenThemeFrameControlHoverKey,
                                 [NSNumber numberWithInt:hoverBtn],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        NSRect titleRect = [self _titleBarRect];
        if (!NSIsEmptyRect(titleRect))
            [self setNeedsDisplayInRect:titleRect];
    }
}

/* Acting on press would hide this window while the button is still down, and the
 * window underneath would take the same press. SkyLightServer does the minimize. */
-(void)mouseUp:(NSEvent *)event {
    [self _updateWindowControlRects];
    NSPoint pos = [event locationInWindow];
    NSNumber *pressedObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlPressedKey);
    int prevPressed = (pressedObj != nil) ? [pressedObj intValue] : 0;
    NSNumber *hoverObj = objc_getAssociatedObject(self, &kEdenThemeFrameControlHoverKey);
    int prevHover = (hoverObj != nil) ? [hoverObj intValue] : 0;
    pointer = pos;
    int hoverBtn = [self _controlButtonAtPoint:pos];
    if (prevPressed != 0 || hoverBtn != prevHover) {
        objc_setAssociatedObject(self, &kEdenThemeFrameControlPressedKey,
                                 [NSNumber numberWithInt:0],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        objc_setAssociatedObject(self, &kEdenThemeFrameControlHoverKey,
                                 [NSNumber numberWithInt:hoverBtn],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        NSRect titleRect = [self _titleBarRect];
        if (!NSIsEmptyRect(titleRect))
            [self setNeedsDisplayInRect:titleRect];
    }

    if(NSPointInRect(_pressedPoint, _closeButtonRect) && NSPointInRect(pos, _closeButtonRect))
        [[self window] performClose:self];
    else if(NSPointInRect(_pressedPoint, _zoomButtonRect) && NSPointInRect(pos, _zoomButtonRect))
        [[self window] performZoom:self];
}

@end
