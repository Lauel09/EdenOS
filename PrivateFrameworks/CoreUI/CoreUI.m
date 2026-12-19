/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CoreUI.m -- Clean-room Apple-compatible CoreUI PrivateFramework.
 *
 * Wraps the BOM-backed Assets.car reader (bom.c, lzfse.c, deepmap2.c, car.c)
 * with CUICatalog, CUIThemeRendition, CUINamedImage, CUINamedColor, and
 * CUINamedData with clean nil fallback when an asset is absent.
 */

#import "CoreUI.h"
#include <dlfcn.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const double CoreUIVersionNumber = 809.0;
const unsigned char CoreUIVersionString[] = "@(#)PROGRAM:CoreUI  PROJECT:CoreUI-809\n";
NSString *const CoreUIErrorDomain = @"com.apple.CoreUI.error";

static NSError *cui_make_error(cui_status_t st, NSString *msg) {
    NSDictionary *info = @{ NSLocalizedDescriptionKey: (msg ?: @"CoreUI catalog error") };
    return [NSError errorWithDomain:CoreUIErrorDomain code:(NSInteger)st userInfo:info];
}

static BOOL cui_is_vector_layout(uint16_t layout) {
    return layout == CUI_LAYOUT_VECTOR || layout == CUI_LAYOUT_VECTOR_RAWD;
}

static void cui_free_rgba_cb(void *info, const void *data, size_t size) {
    (void)info;
    (void)size;
    free((void *)data);
}

/* ========================================================================= */
/* CUIThemeRendition                                                         */
/* ========================================================================= */

@implementation CUIThemeRendition {
    NSString *_name;
    CGFloat _scale;
    uint16_t _layout;
    uint32_t _pixelWidth;
    uint32_t _pixelHeight;
    BOOL _isVectorBased;
    NSString *_utiType;
    NSData *_rawData;
    NSData *_bitmapData;
    uint32_t _bytesPerRow;
    uint32_t _bytesPerPixel;
    cui_pixfmt_t _pixelFormat;
}

@synthesize name = _name;
@synthesize scale = _scale;
@synthesize layout = _layout;
@synthesize pixelWidth = _pixelWidth;
@synthesize pixelHeight = _pixelHeight;
@synthesize isVectorBased = _isVectorBased;
@synthesize utiType = _utiType;
@synthesize rawData = _rawData;
@synthesize bitmapData = _bitmapData;
@synthesize bytesPerRow = _bytesPerRow;
@synthesize bytesPerPixel = _bytesPerPixel;
@synthesize pixelFormat = _pixelFormat;

- (instancetype)_initWithCatalog:(const cui_catalog_t *)cat
                       rendition:(const cui_rendition_t *)rend
                    requestedName:(NSString *)reqName {
    self = [super init];
    if (!self) return nil;
    _name = (rend->name[0] != '\0')
        ? [[NSString alloc] initWithUTF8String:rend->name]
        : [reqName copy];
    if (!_name) _name = @"";
    _scale = (rend->scale_factor > 0) ? ((CGFloat)rend->scale_factor / 100.0) : 1.0;
    _layout = rend->layout;
    _pixelWidth = rend->width;
    _pixelHeight = rend->height;
    _isVectorBased = cui_is_vector_layout(rend->layout);
    if (rend->uti[0] != '\0') {
        _utiType = [[NSString alloc] initWithUTF8String:rend->uti];
    }

    if (rend->payload_kind == CUI_PAYLOAD_RAWD) {
        uint8_t *raw = NULL;
        size_t rawLen = 0;
        if (cui_rendition_decode_rawdata(rend, &raw, &rawLen) == CUI_OK && raw && rawLen > 0) {
            _rawData = [NSData dataWithBytesNoCopy:raw length:rawLen freeWhenDone:YES];
        } else {
            free(raw);
        }
    }

    if (rend->payload_kind == CUI_PAYLOAD_CELM || rend->has_internal_link) {
        cui_bitmap_t bmp;
        memset(&bmp, 0, sizeof(bmp));
        if (cui_catalog_decode_bitmap(cat, rend, &bmp) == CUI_OK && bmp.pixels && bmp.pixels_len > 0) {
            _pixelWidth = bmp.width;
            _pixelHeight = bmp.height;
            _bytesPerRow = bmp.bytes_per_row;
            _bytesPerPixel = bmp.bytes_per_pixel;
            _pixelFormat = bmp.format;
            _bitmapData = [NSData dataWithBytes:bmp.pixels length:bmp.pixels_len];
            cui_bitmap_free(&bmp);
        }
    }

    return self;
}

- (NSSize)size {
    CGFloat sc = (_scale > 0.0) ? _scale : 1.0;
    return NSMakeSize((CGFloat)_pixelWidth / sc, (CGFloat)_pixelHeight / sc);
}

@end

/* ========================================================================= */
/* CUINamedImage                                                             */
/* ========================================================================= */

@implementation CUINamedImage {
    CUIThemeRendition *_rendition;
}

- (instancetype)_initWithRendition:(CUIThemeRendition *)rendition {
    self = [super init];
    if (!self) return nil;
    _rendition = rendition;
    return self;
}

- (NSString *)name           { return _rendition.name; }
- (CGFloat)scale             { return _rendition.scale; }
- (NSSize)size               { return _rendition.size; }
- (NSSize)pixelSize          { return NSMakeSize((CGFloat)_rendition.pixelWidth, (CGFloat)_rendition.pixelHeight); }
- (uint32_t)pixelWidth       { return _rendition.pixelWidth; }
- (uint32_t)pixelHeight      { return _rendition.pixelHeight; }
- (uint16_t)layout           { return _rendition.layout; }
- (BOOL)isVectorBased        { return _rendition.isVectorBased; }
- (nullable NSData *)bitmapData { return _rendition.bitmapData; }
- (uint32_t)bytesPerRow      { return _rendition.bytesPerRow; }
- (uint32_t)bytesPerPixel    { return _rendition.bytesPerPixel; }
- (cui_pixfmt_t)pixelFormat  { return _rendition.pixelFormat; }
- (nullable NSData *)rawData { return _rendition.rawData; }
- (nullable NSString *)utiType { return _rendition.utiType; }

- (nullable CGImageRef)createCGImage {
    NSData *bmp = _rendition.bitmapData;
    uint32_t w = _rendition.pixelWidth;
    uint32_t h = _rendition.pixelHeight;
    if (!bmp || w == 0 || h == 0) return NULL;

    /* Convert decoded BGRA8/BGR8/Gray8/GA8 into standard RGBA8 premultiplied buffer */
    size_t outBpr = (size_t)w * 4;
    size_t outLen = outBpr * (size_t)h;
    uint8_t *rgba = (uint8_t *)malloc(outLen);
    if (!rgba) return NULL;

    const uint8_t *src = (const uint8_t *)[bmp bytes];
    size_t srcLen = [bmp length];
    uint32_t srcBpr = _rendition.bytesPerRow ? _rendition.bytesPerRow : (w * _rendition.bytesPerPixel);
    cui_pixfmt_t fmt = _rendition.pixelFormat;

    for (uint32_t y = 0; y < h; y++) {
        size_t rowOff = (size_t)y * (size_t)srcBpr;
        uint8_t *dstRow = rgba + (size_t)y * outBpr;
        for (uint32_t x = 0; x < w; x++) {
            uint8_t r = 0, g = 0, b = 0, a = 255;
            if (fmt == CUI_PIXFMT_BGRA8 && rowOff + (size_t)x * 4 + 4 <= srcLen) {
                const uint8_t *p = src + rowOff + (size_t)x * 4;
                b = p[0]; g = p[1]; r = p[2]; a = p[3];
            } else if (fmt == CUI_PIXFMT_BGR8 && rowOff + (size_t)x * 3 + 3 <= srcLen) {
                const uint8_t *p = src + rowOff + (size_t)x * 3;
                b = p[0]; g = p[1]; r = p[2]; a = 255;
            } else if (fmt == CUI_PIXFMT_GA8 && rowOff + (size_t)x * 2 + 2 <= srcLen) {
                const uint8_t *p = src + rowOff + (size_t)x * 2;
                r = g = b = p[0]; a = p[1];
            } else if (fmt == CUI_PIXFMT_GRAY8 && rowOff + (size_t)x + 1 <= srcLen) {
                r = g = b = src[rowOff + x]; a = 255;
            }
            dstRow[x * 4 + 0] = r;
            dstRow[x * 4 + 1] = g;
            dstRow[x * 4 + 2] = b;
            dstRow[x * 4 + 3] = a;
        }
    }

    typedef void *(*fn_cs_t)(void);
    typedef void *(*fn_dp_t)(void *, const void *, size_t, void *);
    typedef CGImageRef (*fn_img_t)(size_t, size_t, size_t, size_t, size_t, void *, uint32_t, void *, const CGFloat *, bool, int);
    typedef void (*fn_rel_t)(void *);
    fn_cs_t fnCS = (fn_cs_t)dlsym(RTLD_DEFAULT, "CGColorSpaceCreateDeviceRGB");
    fn_dp_t fnDP = (fn_dp_t)dlsym(RTLD_DEFAULT, "CGDataProviderCreateWithData");
    fn_img_t fnImg = (fn_img_t)dlsym(RTLD_DEFAULT, "CGImageCreate");
    fn_rel_t fnRelCS = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGColorSpaceRelease");
    fn_rel_t fnRelDP = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGDataProviderRelease");
    if (!fnCS || !fnDP || !fnImg) {
        free(rgba);
        return NULL;
    }
    void *cs = fnCS();
    void *dp = fnDP(NULL, rgba, outLen, (void *)&cui_free_rgba_cb);
    CGImageRef img = NULL;
    if (cs && dp) {
        img = fnImg(w, h, 8, 32, outBpr, cs, 1 /* kCGImageAlphaPremultipliedLast */, dp, NULL, false, 0);
    }
    if (dp && fnRelDP) fnRelDP(dp);
    else if (!dp) free(rgba);
    if (cs && fnRelCS) fnRelCS(cs);
    return img;
}

@end

/* ========================================================================= */
/* CUINamedColor                                                             */
/* ========================================================================= */

@implementation CUINamedColor {
    NSString *_name;
    uint32_t _colorSpaceID;
    uint32_t _componentCount;
    double _comps[4];
    CGColorRef _cgColor;
}

@synthesize name = _name;
@synthesize colorSpaceID = _colorSpaceID;
@synthesize componentCount = _componentCount;

- (instancetype)_initWithName:(NSString *)name color:(const cui_color_t *)color {
    self = [super init];
    if (!self) return nil;
    _name = [name copy] ?: @"";
    _colorSpaceID = color->colorspace;
    _componentCount = color->component_count;
    for (int i = 0; i < 4; i++) _comps[i] = color->components[i];
    if (_componentCount == 2) {
        /* Gray + Alpha -> expand to RGBA for convenience accessors */
        double g = _comps[0], a = _comps[1];
        _comps[0] = g; _comps[1] = g; _comps[2] = g; _comps[3] = a;
    } else if (_componentCount == 1) {
        double g = _comps[0];
        _comps[0] = g; _comps[1] = g; _comps[2] = g; _comps[3] = 1.0;
    } else if (_componentCount == 3) {
        _comps[3] = 1.0;
    }

    typedef void *(*fn_cs_t)(void);
    typedef CGColorRef (*fn_col_t)(void *, const CGFloat *);
    typedef void (*fn_rel_t)(void *);
    fn_cs_t fnCS = (fn_cs_t)dlsym(RTLD_DEFAULT, "CGColorSpaceCreateDeviceRGB");
    fn_col_t fnCol = (fn_col_t)dlsym(RTLD_DEFAULT, "CGColorCreate");
    fn_rel_t fnRelCS = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGColorSpaceRelease");
    if (fnCS && fnCol) {
        void *cs = fnCS();
        if (cs) {
            CGFloat cfComps[4] = {
                (CGFloat)_comps[0], (CGFloat)_comps[1],
                (CGFloat)_comps[2], (CGFloat)_comps[3]
            };
            _cgColor = fnCol(cs, cfComps);
            if (fnRelCS) fnRelCS(cs);
        }
    }
    return self;
}

- (void)dealloc {
    if (_cgColor) {
        typedef void (*fn_rel_t)(void *);
        fn_rel_t fnRel = (fn_rel_t)dlsym(RTLD_DEFAULT, "CGColorRelease");
        if (fnRel) fnRel(_cgColor);
        _cgColor = NULL;
    }
}

- (CGFloat)redComponent   { return (CGFloat)_comps[0]; }
- (CGFloat)greenComponent { return (CGFloat)_comps[1]; }
- (CGFloat)blueComponent  { return (CGFloat)_comps[2]; }
- (CGFloat)alphaComponent { return (CGFloat)_comps[3]; }
- (nullable CGColorRef)cgColor { return _cgColor; }

- (NSArray *)components {
    return @[ @(_comps[0]), @(_comps[1]), @(_comps[2]), @(_comps[3]) ];
}

@end

/* ========================================================================= */
/* CUINamedData                                                              */
/* ========================================================================= */

@implementation CUINamedData {
    NSString *_name;
    NSString *_utiType;
    NSData *_data;
}

@synthesize name = _name;
@synthesize utiType = _utiType;
@synthesize data = _data;

- (instancetype)_initWithName:(NSString *)name utiType:(nullable NSString *)uti data:(nullable NSData *)data {
    self = [super init];
    if (!self) return nil;
    _name = [name copy] ?: @"";
    _utiType = [uti copy];
    _data = [data copy];
    return self;
}

@end

/* ========================================================================= */
/* CUICatalog                                                                */
/* ========================================================================= */

@implementation CUICatalog {
    cui_catalog_t *_cat;
    NSData *_backingData;
}

- (nullable instancetype)initWithURL:(NSURL *)url error:(NSError * _Nullable * _Nullable)error {
    if (!url || ![url path]) {
        if (error) *error = cui_make_error(CUI_ERR_INVALID_ARG, @"Invalid catalog URL");
        return nil;
    }
    self = [super init];
    if (!self) return nil;
    cui_status_t st = cui_catalog_open_file([[url path] UTF8String], &_cat);
    if (st != CUI_OK || !_cat) {
        if (error) *error = cui_make_error(st, [NSString stringWithFormat:@"Failed to open Assets.car at %@", [url path]]);
        return nil;
    }
    return self;
}

- (nullable instancetype)initWithData:(NSData *)data error:(NSError * _Nullable * _Nullable)error {
    if (!data || [data length] == 0) {
        if (error) *error = cui_make_error(CUI_ERR_INVALID_ARG, @"Empty catalog data");
        return nil;
    }
    self = [super init];
    if (!self) return nil;
    _backingData = [data copy];
    cui_status_t st = cui_catalog_open_memory((const uint8_t *)[_backingData bytes],
                                              [_backingData length], &_cat);
    if (st != CUI_OK || !_cat) {
        if (error) *error = cui_make_error(st, @"Failed to parse Assets.car from memory");
        return nil;
    }
    return self;
}

- (nullable instancetype)initWithName:(NSString *)name
                           fromBundle:(NSBundle *)bundle
                                error:(NSError * _Nullable * _Nullable)error {
    if (!bundle) {
        if (error) *error = cui_make_error(CUI_ERR_INVALID_ARG, @"Nil bundle");
        return nil;
    }
    NSString *resName = ([name length] > 0) ? name : @"Assets";
    NSString *path = [bundle pathForResource:resName ofType:@"car"];
    if (!path) {
        if (error) *error = cui_make_error(CUI_ERR_NOT_FOUND, @"Assets.car not found in bundle");
        return nil;
    }
    return [self initWithURL:[NSURL fileURLWithPath:path] error:error];
}

- (void)dealloc {
    if (_cat) {
        cui_catalog_close(_cat);
        _cat = NULL;
    }
}

- (uint32_t)renditionCount { return _cat ? cui_catalog_rendition_count(_cat) : 0; }
- (uint32_t)facetCount     { return _cat ? cui_catalog_facet_count(_cat) : 0; }

- (BOOL)hasAppearanceNamed:(NSString *)appearanceName {
    if (!_cat || !appearanceName) return NO;
    uint16_t aid = 0;
    return cui_catalog_find_appearance_id(_cat, [appearanceName UTF8String], &aid) ? YES : NO;
}

- (NSArray *)allImageNames {
    if (!_cat) return @[];
    NSMutableSet *names = [NSMutableSet set];
    uint32_t n = cui_catalog_rendition_count(_cat);
    for (uint32_t i = 0; i < n; i++) {
        const cui_rendition_t *r = cui_catalog_rendition_at(_cat, i);
        if (!r || r->name[0] == '\0') continue;
        if (r->layout == CUI_LAYOUT_COLOR || r->layout == CUI_LAYOUT_DATA ||
            r->layout == CUI_LAYOUT_PACKED_IMAGE || r->layout == CUI_LAYOUT_GRADIENT) {
            continue;
        }
        NSString *s = [[NSString alloc] initWithUTF8String:r->name];
        if (s) [names addObject:s];
    }
    return [[names allObjects] sortedArrayUsingSelector:@selector(compare:)];
}

- (NSArray *)allColorNames {
    if (!_cat) return @[];
    NSMutableSet *names = [NSMutableSet set];
    uint32_t n = cui_catalog_rendition_count(_cat);
    for (uint32_t i = 0; i < n; i++) {
        const cui_rendition_t *r = cui_catalog_rendition_at(_cat, i);
        if (!r || r->name[0] == '\0') continue;
        if (r->layout == CUI_LAYOUT_COLOR || r->payload_kind == CUI_PAYLOAD_COLR) {
            NSString *s = [[NSString alloc] initWithUTF8String:r->name];
            if (s) [names addObject:s];
        }
    }
    return [[names allObjects] sortedArrayUsingSelector:@selector(compare:)];
}

- (const cui_rendition_t *)_lookupRaw:(NSString *)name
                          scaleFactor:(CGFloat)scale
                         displayGamut:(CUIDisplayGamut)gamut
                       appearanceName:(nullable NSString *)appearanceName {
    if (!_cat || [name length] == 0) return NULL;
    cui_lookup_query_t q;
    memset(&q, 0, sizeof(q));
    q.appearance_name = appearanceName ? [appearanceName UTF8String] : NULL;
    q.scale = (scale > 0.0) ? (uint16_t)llround((double)scale) : 0;
    q.display_gamut = (uint16_t)gamut;

    const cui_rendition_t *rend = NULL;
    cui_status_t st = cui_catalog_lookup(_cat, [name UTF8String], &q, &rend);
    if (st != CUI_OK || !rend) return NULL;
    return rend;
}

- (nullable CUIThemeRendition *)renditionWithName:(NSString *)name
                                      scaleFactor:(CGFloat)scale
                                   appearanceName:(nullable NSString *)appearanceName {
    return [self renditionWithName:name
                       scaleFactor:scale
                      displayGamut:CUIDisplayGamutSRGB
                    appearanceName:appearanceName];
}

- (nullable CUIThemeRendition *)renditionWithName:(NSString *)name
                                      scaleFactor:(CGFloat)scale
                                     displayGamut:(CUIDisplayGamut)gamut
                                   appearanceName:(nullable NSString *)appearanceName {
    const cui_rendition_t *rend = [self _lookupRaw:name
                                       scaleFactor:scale
                                      displayGamut:gamut
                                    appearanceName:appearanceName];
    if (!rend) return nil;
    return [[CUIThemeRendition alloc] _initWithCatalog:_cat rendition:rend requestedName:name];
}

- (nullable CUINamedImage *)imageWithName:(NSString *)name scaleFactor:(CGFloat)scale {
    return [self imageWithName:name scaleFactor:scale displayGamut:CUIDisplayGamutSRGB];
}

- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                             displayGamut:(CUIDisplayGamut)gamut {
    CUIThemeRendition *r = [self renditionWithName:name
                                       scaleFactor:scale
                                      displayGamut:gamut
                                    appearanceName:nil];
    if (!r) return nil;
    return [[CUINamedImage alloc] _initWithRendition:r];
}

- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                           appearanceName:(nullable NSString *)appearanceName {
    CUIThemeRendition *r = [self renditionWithName:name
                                       scaleFactor:scale
                                      displayGamut:CUIDisplayGamutSRGB
                                    appearanceName:appearanceName];
    if (!r) return nil;
    return [[CUINamedImage alloc] _initWithRendition:r];
}

- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                              deviceIdiom:(CUIDeviceIdiom)idiom
                           appearanceName:(nullable NSString *)appearanceName {
    (void)idiom;
    return [self imageWithName:name scaleFactor:scale appearanceName:appearanceName];
}

- (nullable CUINamedImage *)iconImageWithName:(NSString *)name
                                  scaleFactor:(CGFloat)scale
                                    pointSize:(CGFloat)pointSize {
    if (!_cat || [name length] == 0) return nil;
    cui_lookup_query_t q;
    memset(&q, 0, sizeof(q));
    q.scale = (scale > 0.0) ? (uint16_t)llround((double)scale) : 1;
    q.display_gamut = (uint16_t)CUIDisplayGamutSRGB;
    uint32_t pt = (pointSize > 0.0) ? (uint32_t)llround((double)pointSize) : 0u;
    const cui_rendition_t *rend = NULL;
    if (cui_catalog_lookup_icon(_cat, [name UTF8String], &q, pt, &rend) != CUI_OK || !rend) {
        return nil;
    }
    CUIThemeRendition *tr = [[CUIThemeRendition alloc] _initWithCatalog:_cat rendition:rend requestedName:name];
    if (!tr) return nil;
    return [[CUINamedImage alloc] _initWithRendition:tr];
}

- (nullable CUINamedImage *)imageWithName:(NSString *)name
                              scaleFactor:(CGFloat)scale
                              desiredSize:(CGSize)desiredSize {
    CGFloat pt = (desiredSize.width >= desiredSize.height) ? desiredSize.width : desiredSize.height;
    CUINamedImage *icon = [self iconImageWithName:name scaleFactor:scale pointSize:pt];
    if (icon) return icon;
    return [self imageWithName:name scaleFactor:scale];
}

- (nullable CGImageRef)createIconImageWithName:(NSString *)name
                                   scaleFactor:(CGFloat)scale
                                     pointSize:(CGFloat)pointSize {
    CUINamedImage *img = [self iconImageWithName:name scaleFactor:scale pointSize:pointSize];
    if (!img) return NULL;
    return [img createCGImage];
}

- (nullable CUINamedColor *)colorWithName:(NSString *)name
                             displayGamut:(CUIDisplayGamut)gamut {
    return [self colorWithName:name displayGamut:gamut appearanceName:nil];
}

- (nullable CUINamedColor *)colorWithName:(NSString *)name
                             displayGamut:(CUIDisplayGamut)gamut
                           appearanceName:(nullable NSString *)appearanceName {
    const cui_rendition_t *rend = [self _lookupRaw:name
                                       scaleFactor:0
                                      displayGamut:gamut
                                    appearanceName:appearanceName];
    if (!rend) return nil;
    cui_color_t col;
    memset(&col, 0, sizeof(col));
    if (cui_rendition_decode_color(rend, &col) != CUI_OK) return nil;
    return [[CUINamedColor alloc] _initWithName:name color:&col];
}

- (nullable CUINamedData *)dataWithName:(NSString *)name {
    const cui_rendition_t *rend = [self _lookupRaw:name
                                       scaleFactor:0
                                      displayGamut:CUIDisplayGamutSRGB
                                    appearanceName:nil];
    if (!rend) return nil;
    uint8_t *raw = NULL;
    size_t rawLen = 0;
    if (cui_rendition_decode_rawdata(rend, &raw, &rawLen) != CUI_OK) {
        free(raw);
        return nil;
    }
    NSData *d = raw ? [NSData dataWithBytesNoCopy:raw length:rawLen freeWhenDone:YES] : [NSData data];
    NSString *uti = (rend->uti[0] != '\0') ? [[NSString alloc] initWithUTF8String:rend->uti] : nil;
    return [[CUINamedData alloc] _initWithName:name utiType:uti data:d];
}

@end
