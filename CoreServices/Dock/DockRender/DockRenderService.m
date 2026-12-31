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
#import <QuartzCore/CALayer.h>
#import <QuartzCore/CAContext.h>
#import <QuartzCore/CATransaction.h>
#import <CoreGraphics/CoreGraphics.h>
#import <notify.h>
#import <math.h>
#import <string.h>

@interface DockRenderService () {
    uint32_t _displayID;
    DockSize _pixelSize;      /* backing pixels */
    double _scale;
    CGSWindowID _wid;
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
    IOSurfaceRef _labelSurf;
    NSString *_labelKey;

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
    NSMutableArray<CALayer *> *_iconSlots;
    NSMutableArray<NSString *> *_iconSlotKeys;
    NSMutableArray<CALayer *> *_indicatorSlots;
    NSMutableArray<CALayer *> *_badgeSlots;
    NSMutableArray<CALayer *> *_sepSlots;
    NSMutableArray<CALayer *> *_stackItemSlots;
    NSMutableArray<NSString *> *_stackItemSlotKeys;

    NSMutableDictionary<NSString *, NSValue *> *_badgeTextureCache;
    NSMutableDictionary<NSNumber *, NSValue *> *_placeholderCache;

    BOOL _started;
    BOOL _treeVisible;
    int _geomToken;

    CGRect _lastReservedPx;
    int32_t _lastReservedOrient;
    BOOL _hasReserved;
}
@end

/* ---- Rasterization helpers ----------------------------------------------- */

static void dock_draw_shelf_shape(CGContextRef ctx, CGRect rect, CGFloat radius, const DockTheme *t,
                                  CGFloat borderPx) {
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
    }
    return self;
}

- (void)dealloc {
    [self stop];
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

- (void)clearLabelTexture {
    if (_labelSurf != NULL) { CFRelease(_labelSurf); _labelSurf = NULL; }
    _labelKey = nil;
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
    if (capW < 2.0) capW = 2.0;
    size_t hpx = (size_t)llround(H);
    size_t cw = (size_t)capW;
    CGFloat borderPx = MAX(1.0, (CGFloat)_theme.borderWidth * (CGFloat)_scale * 0.75);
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
        [CATransaction setDisableActions:YES];
        [CATransaction flush];
        [CATransaction setDisableActions:NO];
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

    /* First commit registers the tree with the compositor. */
    [CATransaction setDisableActions:YES];
    [CATransaction flush];
    [CATransaction setDisableActions:NO];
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
    [CATransaction setDisableActions:YES];
    _rootLayer.hidden = !visible;
    [CATransaction flush];
    [CATransaction setDisableActions:NO];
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

- (IOSurfaceRef)labelSurfaceForText:(NSString *)text widthPx:(CGFloat)w heightPx:(CGFloat)h {
    if (text.length == 0 || w < 2.0 || h < 2.0) {
        return NULL;
    }
    NSString *key = [NSString stringWithFormat:@"%@|%.1fx%.1f", text, w, h];
    if (_labelSurf != NULL && _labelKey != nil && [_labelKey isEqualToString:key]) {
        return _labelSurf;
    }
    [self clearLabelTexture];
    size_t pw = (size_t)llround(w);
    size_t ph = (size_t)llround(h);
    IOSurfaceRef s = DockTextureCreate(pw, ph);
    if (s == NULL) {
        return NULL;
    }
    CGContextRef ctx = DockTextureBegin(s);
    if (ctx != NULL) {
        CGFloat rad = (CGFloat)_theme.tooltipCornerRadius * (CGFloat)_scale;
        if (rad < 3.0) rad = 3.0;
        if (rad > (CGFloat)ph * 0.5) rad = (CGFloat)ph * 0.5;
        CGRect r = CGRectMake(0.5, 0.5, (CGFloat)pw - 1.0, (CGFloat)ph - 1.0);
        DockDrawGradientRoundedRect(ctx, r, rad, _theme.labelBackground, _theme.labelBackground,
                                    _theme.labelStroke,
                                    MAX(1.0, (CGFloat)_theme.borderWidth * (CGFloat)_scale * 0.8));
        CGFloat fontPx = (CGFloat)_theme.bodyFontSize * (CGFloat)_scale;
        DockDrawTextCentered(ctx, text, CGRectMake(0, 0, (CGFloat)pw, (CGFloat)ph), fontPx,
                             _theme.label, YES, NULL, NULL);
        DockTextureEnd(s, ctx);
    }
    _labelSurf = s;
    _labelKey = [key copy];
    return s;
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
    [CATransaction setDisableActions:YES];
    _rootLayer.hidden = !_treeVisible;

    /* ---- Shelf (3-slice) ---- */
    BOOL shelfOn = frame->bar.visible != 0 && frame->bar.shelfOpacity > 0.004 &&
                   frame->bar.shelfW >= 2.0 && frame->bar.shelfH >= 2.0;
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

    [CATransaction flush];
    [CATransaction setDisableActions:NO];
}

@end
