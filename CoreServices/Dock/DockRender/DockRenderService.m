/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockRenderService.m -- per-display Core Animation bar.
 *
 * One fixed-bounds transparent SkyLight window (level 20) anchors the bar and
 * owns the reserved dock strip; all pixels come from ONE remote CAContext
 * whose root layer is a pure CALayer tree:
 *
 *   root
 *    ├── shelfLayer (3-slice: start cap, stretch fill, end cap)
 *    ├── tile slots: iconLayer + indicatorLayer + badgeLayer
 *    ├── separator slots
 *    ├── stack panel + stack item slots (fan / grid)
 *    └── shared labelLayer (hover cartouche)
 *
 * EdenOS's CAContext compositor ignores cornerRadius, gradients and
 * transforms on nodes, so every visual atom is a pre-rasterized BGRA
 * IOSurfaceRef assigned directly to `contents` (zero-copy blit).  Icon
 * surfaces are cached at max magnified size; magnification / bounce / press
 * only update position + affine transform + opacity, inside one
 * CATransaction with actions disabled, flushed once per vblank.
 */

#import "DockRenderService.h"
#import "DockSkyLight.h"
#import "DockIcons.h"
#import "DockTexture.h"
#import "DockTextMetrics.h"
#import <QuartzCore/CALayer.h>
#import <QuartzCore/CAContext.h>
#import <QuartzCore/CATransaction.h>
#import <CoreGraphics/CoreGraphics.h>
#import <notify.h>
#import <pthread.h>
#import <math.h>
#import <string.h>

@interface DockCachedLabel : NSObject
@property (nonatomic, assign) double widthPt;
@property (nonatomic, assign) double heightPt;
@property (nonatomic, assign) IOSurfaceRef surface;
@end

@implementation DockCachedLabel
- (void)dealloc {
    if (_surface != NULL) {
        CFRelease(_surface);
        _surface = NULL;
    }
}
@end

@interface DockRenderService () {
    uint32_t _displayID;
    DockSize _pixelSize;      /* backing pixels */
    double _scale;
    CGSWindowID _wid;
    CGSWindowID _backdropWid;
    CGRect _lastBackdropPx;
    uint64_t _backdropThemeGen;
    BOOL _backdropVisible;
    CAContext *_context;
    CALayer *_rootLayer;

    DockTheme _theme;
    uint64_t _themeGeneration;

    /* Shelf 3-slice */
    CALayer *_shelfLayer;
    CALayer *_shelfStartLayer;
    CALayer *_shelfFillLayer;
    CALayer *_shelfEndLayer;
    IOSurfaceRef _shelfStartSurf;
    IOSurfaceRef _shelfFillSurf;
    IOSurfaceRef _shelfEndSurf;
    CGFloat _shelfTexH;
    CGFloat _shelfCapW;
    uint64_t _shelfTexGen;

    /* Shared label / stack panel */
    CALayer *_labelLayer;
    pthread_mutex_t _labelLock;
    dispatch_queue_t _labelQueue;
    NSMutableDictionary *_labelCache;
    NSMutableSet *_labelInFlight;
    uint64_t _labelCacheEpoch;

    CALayer *_stackPanelLayer;
    IOSurfaceRef _stackPanelSurf;
    CGFloat _stackPanelW;
    CGFloat _stackPanelH;
    uint64_t _stackPanelGen;

    /* Chrome textures */
    IOSurfaceRef _dotIdleSurf;
    IOSurfaceRef _dotActiveSurf;
    IOSurfaceRef _sepVerticalSurf;
    IOSurfaceRef _sepHorizontalSurf;

    /* Layer pools */
    NSMutableArray *_iconSlots;
    NSMutableArray *_iconSlotKeys;
    NSMutableArray *_indicatorSlots;
    NSMutableArray *_badgeSlots;
    NSMutableArray *_sepSlots;
    NSMutableArray *_stackItemSlots;
    NSMutableArray *_stackItemSlotKeys;

    NSMutableDictionary *_badgeTextureCache;
    NSMutableDictionary *_placeholderCache;

    BOOL _started;
    BOOL _treeVisible;
    int _geomToken;

    CGRect _lastReservedPx;
    int32_t _lastReservedOrient;
    BOOL _hasReserved;
}
@end

/* ---- Rasterization helpers ----------------------------------------------- */

/* Classic OS X 10.9 Mavericks 3D perspective metallic glass shelf:
 * sloped trapezoid top deck, crisp front specular lip, and front vertical
 * metallic thickness face touching the bottom edge. */
static void dock_draw_mavericks_shelf(CGContextRef ctx, CGRect rect, const DockTheme *t,
                                      CGFloat scale) {
    CGFloat w = rect.size.width;
    CGFloat h = rect.size.height;
    if (w < 2.0 || h < 4.0)
        return;
    BOOL dark = (t->dark != 0);
    CGFloat sc = (scale >= 1.0) ? scale : 1.0;
    CGFloat faceH = MAX(3.0, 5.5 * sc);
    CGFloat lipH = MAX(1.0, 1.5 * sc);
    CGFloat deckH = MAX(2.0, h - faceH - lipH);
    CGFloat topInset = MIN(20.0 * sc, deckH * 0.42);
    CGFloat x0 = rect.origin.x;
    CGFloat y0 = rect.origin.y; /* CG bottom-up: y0 = bottom, y0 + h = top */

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL)
        return;

    /* 1. Front vertical metallic thickness face (bottom strip [y0 .. y0 + faceH]) */
    {
        CGFloat c[8] = {
            dark ? 26.0 / 255.0 : 134.0 / 255.0, dark ? 30.0 / 255.0 : 146.0 / 255.0,
            dark ? 38.0 / 255.0 : 157.0 / 255.0, dark ? 216.0 / 255.0 : 210.0 / 255.0,
            dark ? 40.0 / 255.0 : 150.0 / 255.0, dark ? 44.0 / 255.0 : 162.0 / 255.0,
            dark ? 52.0 / 255.0 : 173.0 / 255.0, dark ? 216.0 / 255.0 : 210.0 / 255.0,
        };
        CGFloat locs[2] = {0.0, 1.0};
        CGGradientRef g = CGGradientCreateWithColorComponents(cs, c, locs, 2);
        if (g != NULL) {
            CGContextSaveGState(ctx);
            CGContextClipToRect(ctx, CGRectMake(x0, y0, w, faceH));
            CGContextDrawLinearGradient(ctx, g, CGPointMake(x0, y0), CGPointMake(x0, y0 + faceH),
                                        0);
            CGContextRestoreGState(ctx);
            CGGradientRelease(g);
        }
    }

    /* 2. Crisp bright front specular lip ([y0 + faceH .. y0 + faceH + lipH]) */
    CGContextSetRGBFillColor(ctx, dark ? 190.0 / 255.0 : 1.0, dark ? 204.0 / 255.0 : 1.0,
                             dark ? 222.0 / 255.0 : 1.0, dark ? 160.0 / 255.0 : 248.0 / 255.0);
    CGContextFillRect(ctx, CGRectMake(x0, y0 + faceH, w, lipH));

    /* 3. Sloped perspective metallic glass top deck ([y0 + faceH + lipH .. y0 + h]) */
    CGFloat deckY0 = y0 + faceH + lipH;
    CGFloat deckY1 = y0 + h;
    CGMutablePathRef trap = CGPathCreateMutable();
    if (trap != NULL) {
        CGPathMoveToPoint(trap, NULL, x0, deckY0);
        CGPathAddLineToPoint(trap, NULL, x0 + w, deckY0);
        CGPathAddLineToPoint(trap, NULL, x0 + w - topInset, deckY1);
        CGPathAddLineToPoint(trap, NULL, x0 + topInset, deckY1);
        CGPathCloseSubpath(trap);

        CGFloat c[8] = {
            dark ? 58.0 / 255.0 : 230.0 / 255.0, dark ? 66.0 / 255.0 : 238.0 / 255.0,
            dark ? 78.0 / 255.0 : 246.0 / 255.0, 0.84,
            dark ? 40.0 / 255.0 : 210.0 / 255.0, dark ? 46.0 / 255.0 : 224.0 / 255.0,
            dark ? 56.0 / 255.0 : 238.0 / 255.0, dark ? 0.60 : 0.52,
        };
        CGFloat locs[2] = {0.0, 1.0};
        CGGradientRef g = CGGradientCreateWithColorComponents(cs, c, locs, 2);
        if (g != NULL) {
            CGContextSaveGState(ctx);
            CGContextAddPath(ctx, trap);
            CGContextClip(ctx);
            CGContextDrawLinearGradient(ctx, g, CGPointMake(x0, deckY0), CGPointMake(x0, deckY1),
                                        0);
            CGContextRestoreGState(ctx);
            CGGradientRelease(g);
        }

        /* Crisp luminous top back edge and sloped side edges */
        CGContextSaveGState(ctx);
        CGContextAddPath(ctx, trap);
        CGContextSetRGBStrokeColor(ctx, 1.0, 1.0, 1.0, dark ? 0.28 : 0.62);
        CGContextSetLineWidth(ctx, MAX(1.0, sc));
        CGContextStrokePath(ctx);
        CGContextRestoreGState(ctx);
        CGPathRelease(trap);
    }
    CGColorSpaceRelease(cs);
}

static void dock_draw_shelf_shape(CGContextRef ctx, CGRect rect, CGFloat radius, const DockTheme *t,
                                  CGFloat borderPx) {
    if (t->classic) {
        dock_draw_mavericks_shelf(ctx, rect, t, borderPx);
        return;
    }
    CGFloat maxR = MIN(rect.size.width, rect.size.height) * 0.5;
    CGFloat r = radius;
    if (r > maxR) r = maxR;
    if (r < 0) r = 0;
    CGPathRef path = CGPathCreateWithRoundedRect(rect, r, r, NULL);
    if (path == NULL) {
        return;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs != NULL) {
        DockColor bottom = t->shelfShadow;
        DockColor mid = t->shelfBase;
        DockColor top = t->shelfHighlight;
        CGFloat comps[12] = {
            bottom.r, bottom.g, bottom.b, bottom.a,
            mid.r,    mid.g,    mid.b,    mid.a,
            top.r,    top.g,    top.b,    top.a,
        };
        CGFloat locs[3] = { 0.0, 0.55, 1.0 };
        CGGradientRef g = CGGradientCreateWithColorComponents(cs, comps, locs, 3);
        if (g != NULL) {
            CGContextSaveGState(ctx);
            CGContextAddPath(ctx, path);
            CGContextClip(ctx);
            CGContextDrawLinearGradient(ctx, g,
                                        CGPointMake(CGRectGetMidX(rect), CGRectGetMinY(rect)),
                                        CGPointMake(CGRectGetMidX(rect), CGRectGetMaxY(rect)), 0);
            CGContextRestoreGState(ctx);
            CGGradientRelease(g);
        }
        CGColorSpaceRelease(cs);
    }
    if (borderPx > 0.0 && t->shelfStroke.a > 0.001) {
        CGColorRef sc = DockCGCreateColor(t->shelfStroke);
        if (sc != NULL) {
            CGContextSaveGState(ctx);
            CGContextAddPath(ctx, path);
            CGContextSetStrokeColorWithColor(ctx, sc);
            CGContextSetLineWidth(ctx, borderPx);
            CGContextStrokePath(ctx);
            CGContextRestoreGState(ctx);
            CGColorRelease(sc);
        }
    }
    CGPathRelease(path);
}

static void dock_fill_linear_gradient(CGContextRef ctx, CGRect rect, DockColor c0, DockColor c1, BOOL vertical) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL) {
        return;
    }
    CGFloat comps[8] = { c0.r, c0.g, c0.b, c0.a, c1.r, c1.g, c1.b, c1.a };
    CGFloat locs[2] = { 0.0, 1.0 };
    CGGradientRef g = CGGradientCreateWithColorComponents(cs, comps, locs, 2);
    if (g != NULL) {
        CGPoint start, end;
        if (vertical) {
            start = CGPointMake(CGRectGetMidX(rect), CGRectGetMinY(rect));
            end = CGPointMake(CGRectGetMidX(rect), CGRectGetMaxY(rect));
        } else {
            start = CGPointMake(CGRectGetMinX(rect), CGRectGetMidY(rect));
            end = CGPointMake(CGRectGetMaxX(rect), CGRectGetMidY(rect));
        }
        CGContextDrawLinearGradient(ctx, g, start, end, 0);
        CGGradientRelease(g);
    }
    CGColorSpaceRelease(cs);
}

/* ---- Service ------------------------------------------------------------- */

@implementation DockRenderService

@synthesize onIconReady = _onIconReady;
@synthesize onLabelReady = _onLabelReady;
@synthesize onGeometryChanged = _onGeometryChanged;

- (instancetype)initWithDisplayID:(uint32_t)displayID
                           sizePx:(DockSize)sizePx
                     backingScale:(double)backingScale {
    self = [super init];
    if (self != nil) {
        _displayID = displayID;
        _pixelSize = sizePx;
        _scale = backingScale > 0.0 ? backingScale : 1.0;
        _treeVisible = YES;
        _themeGeneration = 1;
        memset(&_theme, 0, sizeof(_theme));
        _theme.valid = 1;
        _theme.dark = 1;
        _theme.dockCornerRadius = 21.0;
        _theme.tooltipCornerRadius = 8.0;
        _theme.stackCornerRadius = 12.0;
        _theme.borderWidth = 1.0;
        _theme.bodyFontSize = 13.0;
        _theme.captionFontSize = 11.0;
        _theme.accentFill = DockColorMake(0.06, 0.46, 0.43, 1.0);
        _theme.label = DockColorMake(1.0, 1.0, 1.0, 0.95);
        _theme.shelfBase = DockColorMake(0.20, 0.21, 0.24, 0.70);
        _theme.shelfHighlight = DockColorMake(0.36, 0.38, 0.42, 0.55);
        _theme.shelfShadow = DockColorMake(0.10, 0.10, 0.12, 0.78);
        _theme.shelfStroke = DockColorMake(1.0, 1.0, 1.0, 0.28);
        _theme.labelBackground = DockColorMake(0.16, 0.17, 0.20, 0.94);
        _theme.labelStroke = DockColorMake(1.0, 1.0, 1.0, 0.24);
        _theme.stackBackground = DockColorMake(0.16, 0.17, 0.20, 0.88);
        _theme.stackStroke = DockColorMake(1.0, 1.0, 1.0, 0.28);
        _theme.badgeBackground = DockColorMake(0.90, 0.26, 0.22, 1.0);
        _theme.badgeText = DockColorMake(1.0, 1.0, 1.0, 1.0);
        _theme.indicatorIdle = DockColorMake(1.0, 1.0, 1.0, 0.45);
        _theme.indicatorActive = DockColorMake(1.0, 1.0, 1.0, 0.95);

        _iconSlots = [[NSMutableArray alloc] init];
        _iconSlotKeys = [[NSMutableArray alloc] init];
        _indicatorSlots = [[NSMutableArray alloc] init];
        _badgeSlots = [[NSMutableArray alloc] init];
        _sepSlots = [[NSMutableArray alloc] init];
        _stackItemSlots = [[NSMutableArray alloc] init];
        _stackItemSlotKeys = [[NSMutableArray alloc] init];
        _badgeTextureCache = [[NSMutableDictionary alloc] init];
        _placeholderCache = [[NSMutableDictionary alloc] init];
        pthread_mutex_init(&_labelLock, NULL);
        _labelQueue = dispatch_queue_create("org.edenos.dock.label-prep", DISPATCH_QUEUE_SERIAL);
        _labelCache = [[NSMutableDictionary alloc] init];
        _labelInFlight = [[NSMutableSet alloc] init];
        _labelCacheEpoch = 1;
    }
    return self;
}

- (void)dealloc {
    [self stop];
    pthread_mutex_destroy(&_labelLock);
}

- (uint32_t)displayID {
    return _displayID;
}

- (uint32_t)windowID {
    return (uint32_t)_wid;
}

- (DockSize)pixelSize {
    return _pixelSize;
}

- (double)backingScale {
    return _scale;
}

/* ---- Texture ownership helpers ------------------------------------------- */

- (void)releaseShelfTextures {
    if (_shelfStartSurf != NULL) { CFRelease(_shelfStartSurf); _shelfStartSurf = NULL; }
    if (_shelfFillSurf != NULL) { CFRelease(_shelfFillSurf); _shelfFillSurf = NULL; }
    if (_shelfEndSurf != NULL) { CFRelease(_shelfEndSurf); _shelfEndSurf = NULL; }
    _shelfTexH = 0;
    _shelfCapW = 0;
    _shelfTexGen = 0;
}

- (void)releaseChromeTextures {
    if (_dotIdleSurf != NULL) { CFRelease(_dotIdleSurf); _dotIdleSurf = NULL; }
    if (_dotActiveSurf != NULL) { CFRelease(_dotActiveSurf); _dotActiveSurf = NULL; }
    if (_sepVerticalSurf != NULL) { CFRelease(_sepVerticalSurf); _sepVerticalSurf = NULL; }
    if (_sepHorizontalSurf != NULL) { CFRelease(_sepHorizontalSurf); _sepHorizontalSurf = NULL; }
}

- (void)clearLabelCache {
    pthread_mutex_lock(&_labelLock);
    _labelCacheEpoch++;
    [_labelCache removeAllObjects];
    [_labelInFlight removeAllObjects];
    pthread_mutex_unlock(&_labelLock);
}

- (void)clearLabelTexture {
    [self clearLabelCache];
}

- (void)clearStackPanelTexture {
    if (_stackPanelSurf != NULL) { CFRelease(_stackPanelSurf); _stackPanelSurf = NULL; }
    _stackPanelW = 0;
    _stackPanelH = 0;
    _stackPanelGen = 0;
}

- (void)clearBadgeCache {
    for (NSValue *v in [_badgeTextureCache objectEnumerator]) {
        IOSurfaceRef s = (IOSurfaceRef)[v pointerValue];
        if (s != NULL) {
            CFRelease(s);
        }
    }
    [_badgeTextureCache removeAllObjects];
}

- (void)clearPlaceholderCache {
    for (NSValue *v in [_placeholderCache objectEnumerator]) {
        IOSurfaceRef s = (IOSurfaceRef)[v pointerValue];
        if (s != NULL) {
            CFRelease(s);
        }
    }
    [_placeholderCache removeAllObjects];
}

/* ---- Theme --------------------------------------------------------------- */

- (void)rebuildChromeTextures {
    [self releaseChromeTextures];
    /* Indicator dots (32 x 32, drawn once, scaled by transform). */
    const size_t dotDim = 32;
    for (int i = 0; i < 2; i++) {
        DockColor c = (i == 0) ? _theme.indicatorIdle : _theme.indicatorActive;
        IOSurfaceRef s = DockTextureCreate(dotDim, dotDim);
        if (s == NULL) {
            continue;
        }
        CGContextRef ctx = DockTextureBegin(s);
        if (ctx != NULL) {
            CGFloat inset = 2.0;
            CGRect r = CGRectMake(inset, inset, (CGFloat)dotDim - 2 * inset, (CGFloat)dotDim - 2 * inset);
            DockDrawEllipse(ctx, r, c, DockColorMake(0, 0, 0, 0), 0);
            DockTextureEnd(s, ctx);
        }
        if (i == 0) {
            _dotIdleSurf = s;
        } else {
            _dotActiveSurf = s;
        }
    }
    /* Separator hairlines with fading ends. */
    for (int i = 0; i < 2; i++) {
        BOOL vertical = (i == 0);
        size_t w = vertical ? 12 : 96;
        size_t h = vertical ? 96 : 12;
        IOSurfaceRef s = DockTextureCreate(w, h);
        if (s == NULL) {
            continue;
        }
        CGContextRef ctx = DockTextureBegin(s);
        if (ctx != NULL) {
            DockColor clear = DockColorMake(_theme.separator.r, _theme.separator.g,
                                            _theme.separator.b, 0.0);
            DockColor solid = _theme.separator;
            if (vertical) {
                dock_fill_linear_gradient(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), clear, solid, YES);
                /* Mirror the top half so both ends fade out. */
                CGRect topHalf = CGRectMake(0, (CGFloat)h * 0.5, (CGFloat)w, (CGFloat)h * 0.5);
                dock_fill_linear_gradient(ctx, topHalf, clear, solid, YES);
            } else {
                dock_fill_linear_gradient(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), clear, solid, NO);
                CGRect rightHalf = CGRectMake((CGFloat)w * 0.5, 0, (CGFloat)w * 0.5, (CGFloat)h);
                dock_fill_linear_gradient(ctx, rightHalf, clear, solid, NO);
            }
            DockTextureEnd(s, ctx);
        }
        if (i == 0) {
            _sepVerticalSurf = s;
        } else {
            _sepHorizontalSurf = s;
        }
    }
}

- (void)rebuildShelfTexturesForHeight:(CGFloat)H {
    [self releaseShelfTextures];
    if (H < 4.0) {
        return;
    }
    CGFloat radius = (CGFloat)_theme.dockCornerRadius * (CGFloat)_scale;
    if (radius < 2.0) radius = 2.0;
    if (radius > H * 0.5) radius = H * 0.5;
    CGFloat capW = ceil(radius);
    if (_theme.classic) {
        CGFloat mavCap = ceil(22.0 * (CGFloat)_scale);
        if (capW < mavCap) capW = mavCap;
    }
    if (capW < 2.0) capW = 2.0;
    size_t hpx = (size_t)llround(H);
    size_t cw = (size_t)capW;
    CGFloat borderPx = MAX(1.0, (CGFloat)_theme.borderWidth * (CGFloat)_scale);
    CGFloat fx = (CGFloat)hpx;

    /* Start cap: left half of a rounded shelf. */
    IOSurfaceRef startSurf = DockTextureCreate(cw, hpx);
    CGContextRef ctx = DockTextureBegin(startSurf);
    if (ctx != NULL) {
        CGContextClipToRect(ctx, CGRectMake(0, 0, capW, fx));
        dock_draw_shelf_shape(ctx, CGRectMake(0, 0, capW * 2.0, fx), radius, &_theme, borderPx);
        DockTextureEnd(startSurf, ctx);
    }
    /* End cap: right half of a rounded shelf. */
    IOSurfaceRef endSurf = DockTextureCreate(cw, hpx);
    ctx = DockTextureBegin(endSurf);
    if (ctx != NULL) {
        CGContextClipToRect(ctx, CGRectMake(0, 0, capW, fx));
        dock_draw_shelf_shape(ctx, CGRectMake(-capW, 0, capW * 2.0, fx), radius, &_theme, borderPx);
        DockTextureEnd(endSurf, ctx);
    }
    /* Stretch fill: 16 px wide slice with the same vertical gradient and the
     * top/bottom border lines; corners fall outside the texture. */
    const size_t fillW = 16;
    IOSurfaceRef fillSurf = DockTextureCreate(fillW, hpx);
    ctx = DockTextureBegin(fillSurf);
    if (ctx != NULL) {
        dock_draw_shelf_shape(ctx, CGRectMake(-radius, 0, (CGFloat)fillW + 2.0 * radius, fx),
                              radius, &_theme, borderPx);
        DockTextureEnd(fillSurf, ctx);
    }
    if (startSurf == NULL || endSurf == NULL || fillSurf == NULL) {
        if (startSurf != NULL) CFRelease(startSurf);
        if (endSurf != NULL) CFRelease(endSurf);
        if (fillSurf != NULL) CFRelease(fillSurf);
        return;
    }
    _shelfStartSurf = startSurf;
    _shelfEndSurf = endSurf;
    _shelfFillSurf = fillSurf;
    _shelfTexH = (CGFloat)hpx;
    _shelfCapW = capW;
    _shelfTexGen = _themeGeneration;
    _shelfStartLayer.contents = (__bridge id)_shelfStartSurf;
    _shelfFillLayer.contents = (__bridge id)_shelfFillSurf;
    _shelfEndLayer.contents = (__bridge id)_shelfEndSurf;
}

- (void)setThemeSnapshot:(const DockTheme *)theme {
    if (theme == NULL) {
        return;
    }
    _theme = *theme;
    if (!_theme.valid) {
        _theme.valid = 1;
    }
    if (_theme.accentFill.a <= 0.01) {
        _theme.accentFill = DockColorMake(0.06, 0.46, 0.43, 1.0);
    }
    if (_theme.bodyFontSize <= 0.0) _theme.bodyFontSize = 13.0;
    if (_theme.tooltipCornerRadius <= 0.0) _theme.tooltipCornerRadius = 8.0;
    if (_theme.stackCornerRadius <= 0.0) _theme.stackCornerRadius = 12.0;
    if (_theme.borderWidth <= 0.0) _theme.borderWidth = 1.0;
    _themeGeneration++;

    [self releaseShelfTextures];
    [self rebuildChromeTextures];
    [self clearBadgeCache];
    [self clearLabelTexture];
    [self clearStackPanelTexture];
    if (_started) {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        [CATransaction commit];
    }
}

/* ---- Layer factories ----------------------------------------------------- */

- (CALayer *)addRootLayerAnchoredCenterWithZ:(CGFloat)z {
    CALayer *l = [CALayer layer];
    l.anchorPoint = CGPointMake(0.5, 0.5);
    l.opacity = 0.0f;
    l.hidden = YES;
    l.zPosition = z;
    [_rootLayer addSublayer:l];
    return l;
}

- (void)appendTileSlotLayers {
    CALayer *icon = [self addRootLayerAnchoredCenterWithZ:10.0];
    CALayer *indicator = [self addRootLayerAnchoredCenterWithZ:16.0];
    CALayer *badge = [self addRootLayerAnchoredCenterWithZ:18.0];
    [_iconSlots addObject:icon];
    [_iconSlotKeys addObject:@""];
    [_indicatorSlots addObject:indicator];
    [_badgeSlots addObject:badge];
}

/* ---- Lifecycle ----------------------------------------------------------- */

- (BOOL)start {
    if (_started) {
        return YES;
    }
    if (_pixelSize.width < 2.0 || _pixelSize.height < 2.0) {
        return NO;
    }
    CGRect full = CGRectMake(0.0, 0.0, _pixelSize.width, _pixelSize.height);
    CGSWindowID wid = [DockSkyLight createFixedWindowWithFramePx:full
                                                           level:DOCK_WINDOW_LEVEL
                                                           title:@"Dock"];
    if (wid == 0) {
        return NO;
    }
    _wid = wid;

    NSDictionary *options = @{ kCAContextDisplayId : [NSNumber numberWithUnsignedInt:_displayID] };
    CAContext *ctx = [CAContext remoteContextWithOptions:options];
    if (ctx == nil) {
        [DockSkyLight releaseWindow:_wid];
        _wid = 0;
        return NO;
    }
    _context = ctx;
    _context.level = (float)DOCK_WINDOW_LEVEL;

    CALayer *root = [CALayer layer];
    root.anchorPoint = CGPointMake(0.0, 0.0);
    root.position = CGPointMake(0.0, 0.0);
    root.bounds = CGRectMake(0.0, 0.0, _pixelSize.width, _pixelSize.height);
    root.hidden = !_treeVisible;
    _rootLayer = root;

    /* Shelf container + three slices (children anchored top-left). */
    _shelfLayer = [CALayer layer];
    _shelfLayer.anchorPoint = CGPointMake(0.5, 0.5);
    _shelfLayer.hidden = YES;
    _shelfLayer.zPosition = 0.0;
    [_rootLayer addSublayer:_shelfLayer];
    for (int i = 0; i < 3; i++) {
        CALayer *slice = [CALayer layer];
        slice.anchorPoint = CGPointMake(0.0, 0.0);
        slice.hidden = YES;
        slice.zPosition = 0.0;
        [_shelfLayer addSublayer:slice];
        if (i == 0) _shelfStartLayer = slice;
        else if (i == 1) _shelfFillLayer = slice;
        else _shelfEndLayer = slice;
    }

    _labelLayer = [self addRootLayerAnchoredCenterWithZ:24.0];
    _stackPanelLayer = [self addRootLayerAnchoredCenterWithZ:20.0];

    [self rebuildChromeTextures];

    _context.layer = _rootLayer;
    _started = YES;

    __weak DockRenderService *weakSelf = self;
    [DockIconCache sharedCache].onReady = ^{
        DockRenderService *strongSelf = weakSelf;
        if (strongSelf != nil && strongSelf.onIconReady != nil) {
            strongSelf.onIconReady();
        }
    };

    /* First commit registers the tree with the compositor. */
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [CATransaction commit];
    [DockSkyLight orderWindow:_wid front:YES];

    if (notify_register_dispatch(CA_DISPLAY_GEOMETRY_NOTIFY_NAME, &_geomToken,
                                 dispatch_get_main_queue(), ^(int token) {
                                     (void)token;
                                     [self handleDisplayGeometryNotification];
                                 }) != NOTIFY_STATUS_OK) {
        _geomToken = 0;
    }
    return YES;
}

- (void)stop {
    if (_geomToken != 0) {
        notify_cancel(_geomToken);
        _geomToken = 0;
    }
    if (!_started) {
        return;
    }
    _started = NO;
    [DockIconCache sharedCache].onReady = nil;
    [_context invalidate];
    _context = nil;
    _rootLayer = nil;
    _shelfLayer = nil;
    _shelfStartLayer = nil;
    _shelfFillLayer = nil;
    _shelfEndLayer = nil;
    _labelLayer = nil;
    _stackPanelLayer = nil;
    [_iconSlots removeAllObjects];
    [_iconSlotKeys removeAllObjects];
    [_indicatorSlots removeAllObjects];
    [_badgeSlots removeAllObjects];
    [_sepSlots removeAllObjects];
    [_stackItemSlots removeAllObjects];
    [_stackItemSlotKeys removeAllObjects];
    [self releaseShelfTextures];
    [self releaseChromeTextures];
    [self clearLabelTexture];
    [self clearStackPanelTexture];
    [self clearBadgeCache];
    [self clearPlaceholderCache];
    if (_backdropWid != 0) {
        [DockSkyLight releaseWindow:_backdropWid];
        _backdropWid = 0;
        _backdropVisible = NO;
        _lastBackdropPx = CGRectZero;
    }
    if (_wid != 0) {
        [DockSkyLight releaseWindow:_wid];
        _wid = 0;
    }
}

- (void)handleDisplayGeometryNotification {
    if (!_started) {
        return;
    }
    DockDisplayInfo *d = [DockSkyLight mainDisplayInfo];
    if (d == nil || d.displayID != _displayID) {
        return;
    }
    if (fabs(d.pixelWidth - _pixelSize.width) < 0.5 &&
        fabs(d.pixelHeight - _pixelSize.height) < 0.5 &&
        fabs(d.scale - _scale) < 0.001) {
        return;
    }
    if (self.onGeometryChanged != nil) {
        self.onGeometryChanged();
    }
}

- (void)setTreeVisible:(BOOL)visible {
    _treeVisible = visible;
    if (!_started || _rootLayer == nil) {
        return;
    }
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _rootLayer.hidden = !visible;
    [CATransaction commit];
}

- (BOOL)isTreeVisible {
    return _treeVisible;
}

- (void)setReservedRectPx:(DockRect)rectPx orientation:(int32_t)orientation {
    CGRect r = CGRectMake((CGFloat)rectPx.x, (CGFloat)rectPx.y,
                          (CGFloat)rectPx.width, (CGFloat)rectPx.height);
    BOOL empty = (r.size.width < 1.0 || r.size.height < 1.0);
    CGRect applied = empty ? CGRectZero : r;
    if (_hasReserved && CGRectEqualToRect(applied, _lastReservedPx) &&
        orientation == _lastReservedOrient) {
        return;
    }
    _hasReserved = YES;
    _lastReservedPx = applied;
    _lastReservedOrient = orientation;
    (void)[DockSkyLight setDockRect:applied orientation:orientation reason:0];
}

/* ---- Icon / badge / label / panel textures ------------------------------- */

- (IOSurfaceRef)placeholderSurfaceForPointSize:(double)pointSize {
    long px = lround((pointSize > 0.0 ? pointSize : 64.0) * (_scale > 0.0 ? _scale : 1.0));
    if (px < 8) px = 8;
    if (px > 1024) px = 1024;
    NSNumber *key = [NSNumber numberWithLong:px];
    NSValue *v = [_placeholderCache objectForKey:key];
    if (v != nil) {
        return (IOSurfaceRef)[v pointerValue];
    }
    IOSurfaceRef s = DockIconCreatePlaceholderTexture(&_theme, (double)px);
    if (s != NULL) {
        [_placeholderCache setObject:[NSValue valueWithPointer:s] forKey:key];
    }
    return s;
}

/*
 * Ensures `layer.contents` holds the right icon surface for the request.
 * Returns the key that the layer now displays (the real key, or @"" while a
 * placeholder is shown and the background rasterizer is still working).
 * Surfaces come straight from the DockIconCache (zero-copy IOSurface).
 */
- (NSString *)applyIconArtToLayer:(CALayer *)layer
                           source:(int32_t)source
                           family:(int32_t)family
                            flags:(int32_t)flags
                        pointSize:(double)pointSize
                             path:(const char *)path
                        harmonyId:(const char *)harmonyId
                         bundleID:(const char *)bundleID
                         shownKey:(NSString *)shownKey
                             outW:(CGFloat *)outW
                             outH:(CGFloat *)outH {
    DockIconRequest req;
    memset(&req, 0, sizeof(req));
    req.source = source;
    req.family = family != 0 ? family : _theme.family;
    req.flags = flags;
    req.pointSize = pointSize > 0.0 ? pointSize : 64.0;
    req.scale = _scale > 0.0 ? _scale : 1.0;
    if (path != NULL) strlcpy(req.path, path, sizeof(req.path));
    if (harmonyId != NULL) strlcpy(req.harmonyId, harmonyId, sizeof(req.harmonyId));
    if (bundleID != NULL) strlcpy(req.bundleID, bundleID, sizeof(req.bundleID));

    NSString *key = DockIconRequestKey(&req);
    NSString *shown = shownKey != nil ? shownKey : @"";
    if (![shown isEqualToString:key]) {
        IOSurfaceRef surf = [[DockIconCache sharedCache] copyTextureForKey:key
                                                                   request:&req
                                                                     theme:&_theme];
        if (surf != NULL) {
            layer.contents = (__bridge id)surf;
            CFRelease(surf);
            shown = key;
        } else {
            IOSurfaceRef ph = [self placeholderSurfaceForPointSize:req.pointSize];
            if (ph != NULL) {
                layer.contents = (__bridge id)ph;
            }
            shown = @"";
        }
    }
    CGFloat w = 0, h = 0;
    id contents = layer.contents;
    if (contents != nil && CFGetTypeID((__bridge CFTypeRef)contents) == IOSurfaceGetTypeID()) {
        IOSurfaceRef s = (__bridge IOSurfaceRef)contents;
        w = (CGFloat)IOSurfaceGetWidth(s);
        h = (CGFloat)IOSurfaceGetHeight(s);
    }
    if (outW != NULL) *outW = w;
    if (outH != NULL) *outH = h;
    return shown;
}

- (IOSurfaceRef)badgeSurfaceForText:(NSString *)text heightPx:(CGFloat)heightPx {
    if (text.length == 0 || heightPx < 4.0) {
        return NULL;
    }
    NSString *key = [NSString stringWithFormat:@"%@|%.1f", text, heightPx];
    NSValue *v = [_badgeTextureCache objectForKey:key];
    if (v != nil) {
        return (IOSurfaceRef)[v pointerValue];
    }
    CGFloat fontPx = MAX(8.0, heightPx * 0.66);
    CGSize ts = DockMeasureText(text, fontPx, YES);
    CGFloat padX = MAX(4.0, heightPx * 0.34);
    CGFloat w = MAX(heightPx, ceil(ts.width + 2.0 * padX));
    size_t pw = (size_t)MAX(4.0, w);
    size_t ph = (size_t)MAX(4.0, llround(heightPx));
    IOSurfaceRef s = DockTextureCreate(pw, ph);
    if (s == NULL) {
        return NULL;
    }
    CGContextRef ctx = DockTextureBegin(s);
    if (ctx != NULL) {
        CGRect r = CGRectMake(0.5, 0.5, (CGFloat)pw - 1.0, (CGFloat)ph - 1.0);
        DockDrawGradientRoundedRect(ctx, r, (CGFloat)ph * 0.5, _theme.badgeBackground,
                                    _theme.badgeBackground, DockColorMake(1, 1, 1, 0.28),
                                    MAX(1.0, (CGFloat)_scale * 0.75));
        DockDrawTextCentered(ctx, text, CGRectMake(0, 0, (CGFloat)pw, (CGFloat)ph), fontPx,
                             _theme.badgeText, YES, NULL, NULL);
        DockTextureEnd(s, ctx);
    }
    [_badgeTextureCache setObject:[NSValue valueWithPointer:s] forKey:key];
    return s;
}

- (NSString *)labelCacheKeyForTitle:(NSString *)title {
    return [NSString stringWithFormat:@"%@|%.3f|%llu", title, _scale,
                                      (unsigned long long)_themeGeneration];
}

- (void)prepareLabelsForTitles:(NSArray<NSString *> *)titles {
    if (titles.count == 0) {
        return;
    }
    DockTheme themeCopy = _theme;
    double scale = _scale > 0.0 ? _scale : 1.0;
    uint64_t themeGen = _themeGeneration;

    for (NSString *raw in titles) {
        if (![raw isKindOfClass:[NSString class]] || raw.length == 0) {
            continue;
        }
        NSString *title = [raw copy];
        NSString *key = [self labelCacheKeyForTitle:title];

        pthread_mutex_lock(&_labelLock);
        BOOL already = ([_labelCache objectForKey:key] != nil) ||
                       ([_labelInFlight containsObject:key]);
        uint64_t epoch = _labelCacheEpoch;
        if (!already) {
            [_labelInFlight addObject:key];
        }
        pthread_mutex_unlock(&_labelLock);

        if (already) {
            continue;
        }

        __weak DockRenderService *weakSelf = self;
        dispatch_async(_labelQueue, ^{
            CGFloat fontPt = (CGFloat)(themeCopy.bodyFontSize > 0.0 ? themeCopy.bodyFontSize : 13.0);
            CGSize ts = DockMeasureText(title, fontPt, YES);
            double quadW = ceil((double)ts.width + 2.0 * (double)DOCK_LABEL_PAD_X_PT);
            double quadH = ceil((double)ts.height + 2.0 * (double)DOCK_LABEL_PAD_Y_PT);
            if (quadW < 12.0) quadW = 12.0;
            if (quadH < 16.0) quadH = 16.0;

            size_t pw = (size_t)llround(quadW * scale);
            size_t ph = (size_t)llround(quadH * scale);
            if (pw < 2) pw = 2;
            if (ph < 2) ph = 2;

            IOSurfaceRef s = DockTextureCreate(pw, ph);
            if (s != NULL) {
                CGContextRef ctx = DockTextureBegin(s);
                if (ctx != NULL) {
                    CGFloat rad = (CGFloat)themeCopy.tooltipCornerRadius * (CGFloat)scale;
                    if (rad < 3.0) rad = 3.0;
                    if (rad > (CGFloat)ph * 0.5) rad = (CGFloat)ph * 0.5;
                    CGRect r = CGRectMake(0.5, 0.5, (CGFloat)pw - 1.0, (CGFloat)ph - 1.0);
                    DockDrawGradientRoundedRect(
                        ctx, r, rad, themeCopy.labelBackground, themeCopy.labelBackground,
                        themeCopy.labelStroke,
                        MAX(1.0, (CGFloat)themeCopy.borderWidth * (CGFloat)scale * 0.8));
                    CGFloat fontPx = fontPt * (CGFloat)scale;
                    DockDrawTextCentered(ctx, title, CGRectMake(0, 0, (CGFloat)pw, (CGFloat)ph),
                                         fontPx, themeCopy.label, YES, NULL, NULL);
                    DockTextureEnd(s, ctx);
                }
            }

            DockRenderService *strongSelf = weakSelf;
            if (strongSelf == nil) {
                if (s != NULL) CFRelease(s);
                return;
            }

            BOOL stored = NO;
            pthread_mutex_lock(&strongSelf->_labelLock);
            [strongSelf->_labelInFlight removeObject:key];
            if (strongSelf->_labelCacheEpoch == epoch &&
                strongSelf->_themeGeneration == themeGen &&
                fabs(strongSelf->_scale - scale) < 0.001 && s != NULL) {
                DockCachedLabel *entry = [[DockCachedLabel alloc] init];
                entry.widthPt = quadW;
                entry.heightPt = quadH;
                entry.surface = s; /* takes ownership */
                [strongSelf->_labelCache setObject:entry forKey:key];
                stored = YES;
            }
            pthread_mutex_unlock(&strongSelf->_labelLock);

            if (!stored) {
                if (s != NULL) CFRelease(s);
                return;
            }

            dispatch_async(dispatch_get_main_queue(), ^{
                DockRenderService *s2 = weakSelf;
                if (s2 != nil && s2.onLabelReady != nil) {
                    s2.onLabelReady();
                }
            });
        });
    }
}

- (BOOL)cachedLabelSizePt:(DockSize *)outSize forTitle:(NSString *)title {
    if (title.length == 0) {
        return NO;
    }
    NSString *key = [self labelCacheKeyForTitle:title];
    pthread_mutex_lock(&_labelLock);
    DockCachedLabel *entry = [_labelCache objectForKey:key];
    BOOL hit = (entry != nil && entry.surface != NULL);
    if (hit && outSize != NULL) {
        outSize->width = entry.widthPt;
        outSize->height = entry.heightPt;
    }
    pthread_mutex_unlock(&_labelLock);

    if (!hit) {
        [self prepareLabelsForTitles:@[ title ]];
    }
    return hit;
}

- (IOSurfaceRef)labelSurfaceForText:(NSString *)text widthPx:(CGFloat)w heightPx:(CGFloat)h {
    (void)w;
    (void)h;
    if (text.length == 0) {
        return NULL;
    }
    NSString *key = [self labelCacheKeyForTitle:text];
    pthread_mutex_lock(&_labelLock);
    DockCachedLabel *entry = [_labelCache objectForKey:key];
    IOSurfaceRef surf = entry != nil ? entry.surface : NULL;
    pthread_mutex_unlock(&_labelLock);
    if (surf == NULL) {
        [self prepareLabelsForTitles:@[ text ]];
    }
    return surf;
}

- (IOSurfaceRef)stackPanelSurfaceForWidth:(CGFloat)w height:(CGFloat)h cornerRadius:(CGFloat)radiusPx {
    if (w < 2.0 || h < 2.0) {
        return NULL;
    }
    if (_stackPanelSurf != NULL && fabs(w - _stackPanelW) < 0.5 && fabs(h - _stackPanelH) < 0.5 &&
        _stackPanelGen == _themeGeneration) {
        return _stackPanelSurf;
    }
    [self clearStackPanelTexture];
    size_t pw = (size_t)llround(w);
    size_t ph = (size_t)llround(h);
    IOSurfaceRef s = DockTextureCreate(pw, ph);
    if (s == NULL) {
        return NULL;
    }
    CGContextRef ctx = DockTextureBegin(s);
    if (ctx != NULL) {
        CGFloat rad = radiusPx;
        if (rad < 4.0) rad = 4.0;
        if (rad > (CGFloat)MIN(pw, ph) * 0.5) rad = (CGFloat)MIN(pw, ph) * 0.5;
        CGRect r = CGRectMake(0.5, 0.5, (CGFloat)pw - 1.0, (CGFloat)ph - 1.0);
        DockColor top = _theme.stackBackground;
        top.r = fmin(1.0, top.r + 0.04);
        top.g = fmin(1.0, top.g + 0.04);
        top.b = fmin(1.0, top.b + 0.04);
        DockDrawGradientRoundedRect(ctx, r, rad, top, _theme.stackBackground,
                                    _theme.stackStroke,
                                    MAX(1.0, (CGFloat)_theme.borderWidth * (CGFloat)_scale));
        DockTextureEnd(s, ctx);
    }
    _stackPanelSurf = s;
    _stackPanelW = w;
    _stackPanelH = h;
    _stackPanelGen = _themeGeneration;
    return s;
}

/* ---- Frame commit -------------------------------------------------------- */

- (void)commitRenderFrame:(const DockRenderFrame *)frame {
    if (!_started || frame == NULL || _rootLayer == nil) {
        return;
    }
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    _rootLayer.hidden = !_treeVisible;

    /* ---- Shelf (3-slice) ---- */
    BOOL shelfOn = frame->bar.visible != 0 && frame->bar.shelfOpacity > 0.004 &&
                   frame->bar.shelfW >= 2.0 && frame->bar.shelfH >= 2.0;
    BOOL wantBackdrop = (shelfOn && _treeVisible && !_theme.classic && !_theme.highContrast);
    if (wantBackdrop) {
        CGRect bdRect = CGRectMake(floor(frame->bar.shelfX), floor(frame->bar.shelfY),
                                   ceil(frame->bar.shelfW), ceil(frame->bar.shelfH));
        if (_backdropWid == 0) {
            _backdropWid = [DockSkyLight createFixedWindowWithFramePx:bdRect
                                                                level:(DOCK_WINDOW_LEVEL - 1)
                                                                title:@"DockBackdrop"];
            _lastBackdropPx = bdRect;
            _backdropThemeGen = 0;
            _backdropVisible = NO;
        } else if (!CGRectEqualToRect(bdRect, _lastBackdropPx)) {
            [DockSkyLight setWindowFramePx:bdRect forWindow:_backdropWid];
            _lastBackdropPx = bdRect;
        }
        if (_backdropWid != 0 && _backdropThemeGen != _themeGeneration) {
            float cr = (float)(_theme.dockCornerRadius * _scale);
            if (cr > (float)(bdRect.size.height * 0.5))
                cr = (float)(bdRect.size.height * 0.5);
            [DockSkyLight setWindowBackdrop:_backdropWid
                                   material:SL_BACKDROP_MATERIAL_DOCK
                                 appearance:(_theme.dark ? 2 : 1)
                                 blurRadius:-1.0f
                               cornerRadius:cr
                                tintOpacity:-1.0f];
            _backdropThemeGen = _themeGeneration;
        }
        if (_backdropWid != 0 && !_backdropVisible) {
            [DockSkyLight orderWindow:_backdropWid front:YES];
            _backdropVisible = YES;
        }
    } else if (_backdropWid != 0 && _backdropVisible) {
        [DockSkyLight orderWindow:_backdropWid front:NO];
        _backdropVisible = NO;
    }
    if (shelfOn) {
        CGFloat H = (CGFloat)frame->bar.shelfH;
        if (_shelfStartSurf == NULL || fabs(H - _shelfTexH) > 0.5 ||
            _shelfTexGen != _themeGeneration) {
            [self rebuildShelfTexturesForHeight:H];
        }
        if (_shelfStartSurf != NULL) {
            CGFloat x = (CGFloat)frame->bar.shelfX;
            CGFloat y = (CGFloat)frame->bar.shelfY;
            CGFloat w = (CGFloat)frame->bar.shelfW;
            CGFloat capW = MIN(_shelfCapW, w * 0.5);
            _shelfLayer.hidden = NO;
            _shelfLayer.bounds = CGRectMake(0, 0, w, H);
            _shelfLayer.position = CGPointMake(x + w * 0.5, y + H * 0.5);
            _shelfLayer.opacity = (float)frame->bar.shelfOpacity;

            _shelfStartLayer.hidden = NO;
            _shelfStartLayer.bounds = CGRectMake(0, 0, capW, H);
            _shelfStartLayer.position = CGPointMake(0, 0);

            CGFloat fillW = w - 2.0 * capW;
            _shelfFillLayer.hidden = (fillW < 0.5);
            _shelfFillLayer.bounds = CGRectMake(0, 0, MAX(0.5, fillW), H);
            _shelfFillLayer.position = CGPointMake(capW, 0);

            _shelfEndLayer.hidden = NO;
            _shelfEndLayer.bounds = CGRectMake(0, 0, capW, H);
            _shelfEndLayer.position = CGPointMake(w - capW, 0);
        } else {
            _shelfLayer.hidden = YES;
        }
    } else {
        _shelfLayer.hidden = YES;
    }

    /* ---- Tiles ---- */
    uint32_t n = frame->tileCount;
    const DockRenderTile *tiles = frame->tiles;
    if (n > 0 && tiles == NULL) {
        n = 0;
    }
    while (_iconSlots.count < n) {
        [self appendTileSlotLayers];
    }
    for (uint32_t i = 0; i < n; i++) {
        const DockRenderTile *rt = &tiles[i];
        CALayer *icon = _iconSlots[i];
        CALayer *ind = _indicatorSlots[i];
        CALayer *badge = _badgeSlots[i];
        if (rt->opacity <= 0.01 || rt->drawSize <= 1.0) {
            icon.hidden = YES;
            ind.hidden = YES;
            badge.hidden = YES;
            continue;
        }
        NSString *newKey = [self applyIconArtToLayer:icon
                                              source:rt->iconSource
                                              family:rt->iconFamily
                                               flags:rt->iconFlags
                                           pointSize:rt->iconPointSize
                                                path:rt->iconPath
                                           harmonyId:rt->iconHarmonyId
                                            bundleID:rt->iconBundleID
                                            shownKey:_iconSlotKeys[i]
                                                outW:NULL
                                                outH:NULL];
        /* Texture dimensions are read back from the layer contents. */
        CGFloat texW = (CGFloat)rt->drawSize, texH = (CGFloat)rt->drawSize;
        id contents = icon.contents;
        if (contents != nil && CFGetTypeID((__bridge CFTypeRef)contents) == IOSurfaceGetTypeID()) {
            IOSurfaceRef s = (__bridge IOSurfaceRef)contents;
            CGFloat sw = (CGFloat)IOSurfaceGetWidth(s);
            CGFloat sh = (CGFloat)IOSurfaceGetHeight(s);
            if (sw > 0.5 && sh > 0.5) {
                texW = sw;
                texH = sh;
            }
        }
        _iconSlotKeys[i] = newKey;
        CGFloat press = rt->pressScale > 0.01 ? (CGFloat)rt->pressScale : 1.0;
        CGFloat sx = (CGFloat)rt->drawSize / texW * press;
        CGFloat sy = (CGFloat)rt->drawSize / texH * press;
        icon.hidden = NO;
        icon.bounds = CGRectMake(0, 0, texW, texH);
        icon.position = CGPointMake((CGFloat)rt->centerX, (CGFloat)rt->centerY);
        icon.transform = CATransform3DMakeScale(sx, sy, 1.0);
        icon.opacity = (float)rt->opacity;

        /* Running indicator dot (scaled from a cached 32 px dot texture). */
        if (rt->indicatorOpacity > 0.01 && rt->indicatorDiameter >= 1.0 &&
            (rt->indicatorActive ? _dotActiveSurf : _dotIdleSurf) != NULL) {
            IOSurfaceRef dot = rt->indicatorActive ? _dotActiveSurf : _dotIdleSurf;
            ind.contents = (__bridge id)dot;
            ind.hidden = NO;
            CGFloat dotW = (CGFloat)IOSurfaceGetWidth(dot);
            if (dotW < 1.0) dotW = 1.0;
            ind.bounds = CGRectMake(0, 0, dotW, dotW);
            ind.position = CGPointMake((CGFloat)rt->indicatorCenterX, (CGFloat)rt->indicatorCenterY);
            ind.transform = CATransform3DMakeScale((CGFloat)rt->indicatorDiameter / dotW,
                                                   (CGFloat)rt->indicatorDiameter / dotW, 1.0);
            ind.opacity = (float)rt->indicatorOpacity;
        } else {
            ind.hidden = YES;
        }

        /* Badge pill (cached per text + height + theme generation). */
        if ((rt->flags & DOCK_RENDER_TILE_HAS_BADGE) != 0 && rt->badgeOpacity > 0.01 &&
            rt->badgeHeight >= 4.0 && rt->badgeText[0] != '\0') {
            NSString *text = [NSString stringWithUTF8String:rt->badgeText];
            IOSurfaceRef bs = text.length > 0
                                  ? [self badgeSurfaceForText:text heightPx:(CGFloat)rt->badgeHeight]
                                  : NULL;
            if (bs != NULL) {
                CGFloat bw = (CGFloat)IOSurfaceGetWidth(bs);
                CGFloat bh = (CGFloat)IOSurfaceGetHeight(bs);
                badge.contents = (__bridge id)bs;
                badge.hidden = NO;
                badge.bounds = CGRectMake(0, 0, bw, bh);
                badge.position = CGPointMake((CGFloat)rt->badgeCenterX, (CGFloat)rt->badgeCenterY);
                badge.transform = CATransform3DIdentity;
                badge.opacity = (float)rt->badgeOpacity;
            } else {
                badge.hidden = YES;
            }
        } else {
            badge.hidden = YES;
        }
    }
    for (NSUInteger i = n; i < _iconSlots.count; i++) {
        ((CALayer *)_iconSlots[i]).hidden = YES;
        ((CALayer *)_indicatorSlots[i]).hidden = YES;
        ((CALayer *)_badgeSlots[i]).hidden = YES;
        if (i < _iconSlotKeys.count) {
            _iconSlotKeys[i] = @"";
        }
    }

    /* ---- Separators ---- */
    uint32_t sepN = frame->separatorCount;
    const DockRenderSeparator *seps = frame->separators;
    if (sepN > 0 && seps == NULL) {
        sepN = 0;
    }
    while (_sepSlots.count < sepN) {
        CALayer *l = [self addRootLayerAnchoredCenterWithZ:14.0];
        [_sepSlots addObject:l];
    }
    for (NSUInteger i = 0; i < _sepSlots.count; i++) {
        CALayer *l = _sepSlots[i];
        if (i >= sepN) {
            l.hidden = YES;
            continue;
        }
        const DockRenderSeparator *rs = &seps[i];
        BOOL verticalHairline = (rs->orientation == DOCK_ORIENTATION_BOTTOM);
        IOSurfaceRef tex = verticalHairline ? _sepVerticalSurf : _sepHorizontalSurf;
        if (rs->opacity <= 0.01 || tex == NULL || rs->width < 0.2 || rs->height < 0.2) {
            l.hidden = YES;
            continue;
        }
        l.contents = (__bridge id)tex;
        l.hidden = NO;
        l.bounds = CGRectMake(0, 0, (CGFloat)rs->width, (CGFloat)rs->height);
        l.position = CGPointMake((CGFloat)rs->centerX, (CGFloat)rs->centerY);
        l.opacity = (float)rs->opacity;
    }

    /* ---- Expanded stack panel + items ---- */
    BOOL stackOn = frame->stack.visible != 0 && frame->stack.panelOpacity > 0.005 &&
                   frame->stack.panelW >= 2.0 && frame->stack.panelH >= 2.0;
    if (stackOn) {
        IOSurfaceRef ps = [self stackPanelSurfaceForWidth:(CGFloat)frame->stack.panelW
                                                    height:(CGFloat)frame->stack.panelH
                                              cornerRadius:(CGFloat)frame->stack.cornerRadius];
        if (ps != NULL) {
            _stackPanelLayer.contents = (__bridge id)ps;
            _stackPanelLayer.hidden = NO;
            _stackPanelLayer.bounds = CGRectMake(0, 0, (CGFloat)frame->stack.panelW,
                                                 (CGFloat)frame->stack.panelH);
            _stackPanelLayer.position = CGPointMake((CGFloat)frame->stack.panelX +
                                                        (CGFloat)frame->stack.panelW * 0.5,
                                                    (CGFloat)frame->stack.panelY +
                                                        (CGFloat)frame->stack.panelH * 0.5);
            _stackPanelLayer.opacity = (float)frame->stack.panelOpacity;
        } else {
            _stackPanelLayer.hidden = YES;
        }
    } else {
        _stackPanelLayer.hidden = YES;
    }

    uint32_t itemN = stackOn ? frame->stack.itemCount : 0;
    const DockRenderStackItem *items = frame->stack.items;
    if (itemN > 0 && items == NULL) {
        itemN = 0;
    }
    while (_stackItemSlots.count < itemN) {
        CALayer *l = [self addRootLayerAnchoredCenterWithZ:22.0];
        [_stackItemSlots addObject:l];
        [_stackItemSlotKeys addObject:@""];
    }
    for (uint32_t i = 0; i < itemN; i++) {
        const DockRenderStackItem *it = &items[i];
        CALayer *l = _stackItemSlots[i];
        if (it->opacity <= 0.01 || it->drawSize <= 1.0) {
            l.hidden = YES;
            continue;
        }
        NSString *newKey = [self applyIconArtToLayer:l
                                              source:it->iconSource
                                              family:it->iconFamily
                                               flags:it->iconFlags
                                           pointSize:it->iconPointSize
                                                path:it->iconPath
                                           harmonyId:it->iconHarmonyId
                                            bundleID:it->iconBundleID
                                            shownKey:_stackItemSlotKeys[i]
                                                outW:NULL
                                                outH:NULL];
        _stackItemSlotKeys[i] = newKey;
        CGFloat texW = (CGFloat)it->drawSize, texH = (CGFloat)it->drawSize;
        id contents = l.contents;
        if (contents != nil && CFGetTypeID((__bridge CFTypeRef)contents) == IOSurfaceGetTypeID()) {
            IOSurfaceRef s = (__bridge IOSurfaceRef)contents;
            CGFloat sw = (CGFloat)IOSurfaceGetWidth(s);
            CGFloat sh = (CGFloat)IOSurfaceGetHeight(s);
            if (sw > 0.5 && sh > 0.5) {
                texW = sw;
                texH = sh;
            }
        }
        l.hidden = NO;
        l.bounds = CGRectMake(0, 0, texW, texH);
        l.position = CGPointMake((CGFloat)it->centerX, (CGFloat)it->centerY);
        l.transform = CATransform3DMakeScale((CGFloat)it->drawSize / texW,
                                             (CGFloat)it->drawSize / texH, 1.0);
        l.opacity = (float)it->opacity;
    }
    for (NSUInteger i = itemN; i < _stackItemSlots.count; i++) {
        ((CALayer *)_stackItemSlots[i]).hidden = YES;
        if (i < _stackItemSlotKeys.count) {
            _stackItemSlotKeys[i] = @"";
        }
    }

    /* ---- Shared hover label ---- */
    if (frame->label.visible != 0 && frame->label.opacity > 0.005 &&
        frame->label.width >= 2.0 && frame->label.height >= 2.0 && frame->label.text[0] != '\0') {
        NSString *text = [NSString stringWithUTF8String:frame->label.text];
        IOSurfaceRef ls = text.length > 0
                              ? [self labelSurfaceForText:text
                                                  widthPx:(CGFloat)frame->label.width
                                                 heightPx:(CGFloat)frame->label.height]
                              : NULL;
        if (ls != NULL) {
            _labelLayer.contents = (__bridge id)ls;
            _labelLayer.hidden = NO;
            _labelLayer.bounds = CGRectMake(0, 0, (CGFloat)frame->label.width,
                                            (CGFloat)frame->label.height);
            _labelLayer.position = CGPointMake((CGFloat)frame->label.centerX,
                                               (CGFloat)frame->label.centerY);
            _labelLayer.opacity = (float)frame->label.opacity;
        } else {
            _labelLayer.hidden = YES;
        }
    } else {
        _labelLayer.hidden = YES;
    }

    [CATransaction commit];
}

@end
