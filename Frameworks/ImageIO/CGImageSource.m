/* SPDX-License-Identifier: MPL-2.0 */
/* ImageIO-owned CGImageSource entry points. The decode engine is Onyx2D
   (the same code CoreGraphics delegates to); this wrapper owns the
   ImageIO surface: incremental sources, data-provider sources, source
   type identifiers, and property augmentation the host ImageIO reports
   (PNG pHYs/gAMA/{TIFF}, JPEG {JFIF}, GIF canvas/{GIF}) plus decoded
   image format normalization (PNG colour type, GIF transparency). */
#import <ImageIO/CGImageSource.h>
#import <ImageIO/CGImageProperties.h>
#import <CoreGraphics/CGImage.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGDataProvider.h>
#import <CoreGraphics/CGContext.h>
#import <CoreGraphics/CGBitmapContext.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSMutableDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSObjCRuntime.h>
#import <Onyx2D/O2ImageSource.h>
#import <Onyx2D/O2ColorSpace.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

const CFStringRef kCGImageSourceTypeIdentifierHint = (CFStringRef)@"kCGImageSourceTypeIdentifierHint";
const CFStringRef kCGImageSourceShouldCache = (CFStringRef)@"kCGImageSourceShouldCache";
const CFStringRef kCGImageSourceShouldAllowFloat = (CFStringRef)@"kCGImageSourceShouldAllowFloat";
const CFStringRef kCGImageSourceCreateThumbnailFromImageIfAbsent = (CFStringRef)@"kCGImageSourceCreateThumbnailFromImageIfAbsent";
const CFStringRef kCGImageSourceCreateThumbnailFromImageAlways = (CFStringRef)@"kCGImageSourceCreateThumbnailFromImageAlways";
const CFStringRef kCGImageSourceThumbnailMaxPixelSize = (CFStringRef)@"kCGImageSourceThumbnailMaxPixelSize";
const CFStringRef kCGImageSourceCreateThumbnailWithTransform = (CFStringRef)@"kCGImageSourceCreateThumbnailWithTransform";

/* ---------- small helpers ---------- */
static uint32_t be32(const unsigned char *p) { return ((uint32_t)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static uint16_t be16(const unsigned char *p) { return (p[0] << 8) | p[1]; }

/* ---------- TIFF (EXIF) parsing ---------- */
typedef struct {
    BOOL hasOrientation; int orientation;
    BOOL hasXRes; double xres;
    BOOL hasYRes; double yres;
    BOOL hasResUnit; int resUnit;
    BOOL hasColorSpace; int colorSpace;
    BOOL hasPixelX; uint32_t pixelX;
    BOOL hasPixelY; uint32_t pixelY;
    BOOL hasExposure; double exposure;
    BOOL hasFNumber; double fnumber;
    BOOL hasISO; int iso;
    BOOL hasDTO; char dto[64];
    BOOL hasExifVersion; unsigned char exifVersion[4];
    BOOL hasFocal; double focal;
    BOOL hasCompression; int compression;
    BOOL hasPhotometric; int photometric;
    BOOL hasWidth; uint32_t width;
    BOOL hasHeight; uint32_t height;
    BOOL hasBits; int bits;
} tiffinfo;

static void parse_tiff(const unsigned char *p, uint32_t len, tiffinfo *out)
{
    memset(out, 0, sizeof *out);
    if (len < 8) return;
    int be;
    if (p[0] == 'M' && p[1] == 'M') be = 1;
    else if (p[0] == 'I' && p[1] == 'I') be = 0;
    else return;
    #define U16(o) (be ? (uint16_t)(((p)[o] << 8) | (p)[(o)+1]) : (uint16_t)((p)[o] | ((p)[(o)+1] << 8)))
    #define U32(o) (be ? be32(p + (o)) : (uint32_t)((p)[o] | ((p)[(o)+1] << 8) | ((p)[(o)+2] << 16) | ((p)[(o)+3] << 24)))
    if (U16(2) != 42) return;
    uint32_t ifd0 = U32(4);
    uint32_t exifIfd = 0;
    for (int pass = 0; pass < 2; pass++) {
        uint32_t off = pass == 0 ? ifd0 : exifIfd;
        if (off == 0 || off + 2 > len) break;
        uint32_t n = U16(off);
        if (n > 128) break;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t e = off + 2 + i * 12;
            if (e + 12 > len) break;
            uint16_t tag = U16(e), type = U16(e + 2);
            uint32_t valoff = U32(e + 8);
            if (pass == 0 && tag == 0x8769) { exifIfd = valoff; continue; }
            if (tag == 0x0112 && type == 3) { out->hasOrientation = YES; out->orientation = U16(e + 8); }
            else if (tag == 0x011A && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasXRes = YES; out->xres = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x011B && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasYRes = YES; out->yres = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x0128 && type == 3) { out->hasResUnit = YES; out->resUnit = U16(e + 8); }
            else if (pass == 1 && tag == 0xA001 && type == 3) { out->hasColorSpace = YES; out->colorSpace = U16(e + 8); }
            else if (pass == 1 && tag == 0xA002) { out->hasPixelX = YES; out->pixelX = valoff; }
            else if (pass == 1 && tag == 0xA003) { out->hasPixelY = YES; out->pixelY = valoff; }
            else if (tag == 0x829A && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasExposure = YES; out->exposure = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x829D && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasFNumber = YES; out->fnumber = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x8827 && type == 3) { out->hasISO = YES; out->iso = U16(e + 8); }
            else if (tag == 0x9000 && type == 7 && U32(e + 4) >= 4) {
                uint32_t cnt = U32(e + 4);
                const unsigned char *v = cnt <= 4 ? p + e + 8 : p + valoff;
                if (cnt <= 4 || valoff + 4 <= len) {
                    out->hasExifVersion = YES;
                    for (int k = 0; k < 4; k++) out->exifVersion[k] = v[k];
                }
            }
            else if (tag == 0x9003 && type == 2) {
                uint32_t cnt = U32(e + 4);
                if (valoff < len) {
                    uint32_t n = cnt < sizeof out->dto ? cnt : sizeof out->dto - 1;
                    if (n > len - valoff) n = len - valoff;
                    memcpy(out->dto, p + valoff, n);
                    out->dto[n] = 0;
                    while (n > 0 && out->dto[n - 1] == 0) out->dto[--n] = 0;
                    out->hasDTO = YES;
                }
            }
            else if (tag == 0x920A && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasFocal = YES; out->focal = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x0103 && type == 3) { out->hasCompression = YES; out->compression = U16(e + 8); }
            else if (tag == 0x0106 && type == 3) { out->hasPhotometric = YES; out->photometric = U16(e + 8); }
            else if (tag == 0x0100 && type == 3) { out->hasWidth = YES; out->width = U16(e + 8); }
            else if (tag == 0x0101 && type == 3) { out->hasHeight = YES; out->height = U16(e + 8); }
            else if (tag == 0x0102 && type == 3 && U32(e + 4) >= 1) {
                out->hasBits = YES;
                out->bits = U32(e + 4) <= 2 ? U16(e + 8) : (valoff < len ? U16(valoff) : U16(e + 8));
            }
        }
    }
    #undef U16
    #undef U32
}

/* ---------- PNG chunk parsing ---------- */
typedef struct {
    BOOL ok;
    uint32_t width, height;
    int depth, ctype, interlace;
    BOOL hasTRNS;
    BOOL hasGama; uint32_t gama;
    BOOL hasSRGB; int srgbIntent;
    BOOL hasPLTE; uint32_t plteCount; const unsigned char *plte;
    BOOL hasPhys; uint32_t physX, physY; int physUnit;
    BOOL hasCHRM; double chrm[8];
    const unsigned char *exif; uint32_t exifLen;
} pnginfo;

static void parse_png(const unsigned char *p, CFIndex len, pnginfo *out)
{
    memset(out, 0, sizeof *out);
    if (len < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return;
    CFIndex pos = 8;
    while (pos + 12 <= len) {
        uint32_t clen = be32(p + pos);
        const unsigned char *type = p + pos + 4;
        const unsigned char *data = p + pos + 8;
        if (pos + 12 + (CFIndex)clen > len) break;
        if (!memcmp(type, "IHDR", 4) && clen >= 13) {
            out->width = be32(data); out->height = be32(data + 4);
            out->depth = data[8]; out->ctype = data[9]; out->interlace = data[12];
            out->ok = YES;
        } else if (!memcmp(type, "gAMA", 4) && clen >= 4) { out->hasGama = YES; out->gama = be32(data); }
        else if (!memcmp(type, "sRGB", 4)) { out->hasSRGB = YES; out->srgbIntent = clen ? data[0] : 0; }
        else if (!memcmp(type, "PLTE", 4)) { out->hasPLTE = YES; out->plteCount = clen / 3; out->plte = data; }
        else if (!memcmp(type, "tRNS", 4)) out->hasTRNS = YES;
        else if (!memcmp(type, "pHYs", 4) && clen >= 9) {
            out->hasPhys = YES; out->physX = be32(data); out->physY = be32(data + 4); out->physUnit = data[8];
        } else if (!memcmp(type, "cHRM", 4) && clen >= 32) {
            out->hasCHRM = YES;
            for (int i = 0; i < 8; i++) out->chrm[i] = be32(data + i * 4) / 100000.0;
        } else if (!memcmp(type, "eXIf", 4)) { out->exif = data; out->exifLen = clen; }
        else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + clen;
    }
}

/* ---------- APNG (animated PNG) ---------- */
#define APNG_MAX_FRAMES 128
typedef struct {
    BOOL ok;
    uint32_t width, height;
    int depth, ctype, interlace;
    uint32_t numFrames, numPlays;
    int frameCount;
    uint32_t frameNum[APNG_MAX_FRAMES], frameDen[APNG_MAX_FRAMES];
} apnginfo;

static void parse_apng(const unsigned char *p, CFIndex len, apnginfo *out)
{
    memset(out, 0, sizeof *out);
    if (len < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return;
    CFIndex pos = 8;
    while (pos + 12 <= len) {
        uint32_t clen = be32(p + pos);
        const unsigned char *type = p + pos + 4;
        const unsigned char *data = p + pos + 8;
        if (pos + 12 + (CFIndex)clen > len) break;
        if (!memcmp(type, "IHDR", 4) && clen >= 13) {
            out->width = be32(data); out->height = be32(data + 4);
            out->depth = data[8]; out->ctype = data[9]; out->interlace = data[12];
        } else if (!memcmp(type, "acTL", 4) && clen >= 8) {
            out->numFrames = be32(data); out->numPlays = be32(data + 4);
        } else if (!memcmp(type, "fcTL", 4) && clen >= 26) {
            if (out->frameCount < APNG_MAX_FRAMES) {
                out->frameNum[out->frameCount] = be16(data + 20);
                out->frameDen[out->frameCount] = be16(data + 22);
            }
            out->frameCount++;
        } else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + clen;
    }
    out->ok = (out->width && out->height && out->numFrames > 0) ? YES : NO;
}

static double apng_delay_raw(uint32_t num, uint32_t den)
{
    /* a zero denominator means 1/100 s (APNG spec) */
    return den ? (double)num / (double)den : (double)num / 100.0;
}
static double apng_delay_clamped(double raw) { return raw < 0.05 ? 0.05 : raw; }

/* ---------- JPEG segment parsing ---------- */
typedef struct {
    BOOL hasSOF; int precision; uint32_t width, height; int components;
    BOOL hasJFIF; int jfifMajor, jfifMinor, jfifUnit; uint32_t jfifX, jfifY;
    BOOL hasExif; tiffinfo exif;
} jpeginfo;

static void parse_jpeg(const unsigned char *p, CFIndex len, jpeginfo *out)
{
    memset(out, 0, sizeof *out);
    if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) return;
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned char marker = p[i + 1];
        if (marker == 0xFF) { i++; continue; }
        if (marker == 0xDA || marker == 0xD9) break;
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) { i += 2; continue; }
        uint32_t seglen = be16(p + i + 2);
        if (seglen < 2 || i + 2 + (CFIndex)seglen > len) break;
        const unsigned char *seg = p + i + 4;
        uint32_t segdata = seglen - 2;
        if (marker == 0xE0 && segdata >= 12 && !memcmp(seg, "JFIF\0", 5)) {
            out->hasJFIF = YES;
            out->jfifMajor = seg[5]; out->jfifMinor = seg[6]; out->jfifUnit = seg[7];
            out->jfifX = be16(seg + 8); out->jfifY = be16(seg + 10);
        } else if (marker == 0xE1 && segdata >= 6 && !memcmp(seg, "Exif\0\0", 6)) {
            out->hasExif = YES;
            parse_tiff(seg + 6, segdata - 6, &out->exif);
        } else if ((marker == 0xC0 || marker == 0xC1 || marker == 0xC2) && segdata >= 6) {
            out->hasSOF = YES;
            out->precision = seg[0]; out->height = be16(seg + 1); out->width = be16(seg + 3); out->components = seg[5];
        }
        i += 2 + seglen;
    }
}

/* ---------- GIF parsing ---------- */
#define GIF_MAX_FRAMES 64
typedef struct {
    BOOL ok;
    uint32_t width, height;
    BOOL hasGlobalColorMap;
    int frameCount;
    BOOL frameTrans[GIF_MAX_FRAMES];
    BOOL frameHasDelay[GIF_MAX_FRAMES];
    int frameDelayCs[GIF_MAX_FRAMES];
    BOOL frameHasRect[GIF_MAX_FRAMES];
    uint32_t frameX[GIF_MAX_FRAMES], frameY[GIF_MAX_FRAMES], frameW[GIF_MAX_FRAMES], frameH[GIF_MAX_FRAMES];
    BOOL hasLoop; int loopCount;
} gifinfo;

static void parse_gif(const unsigned char *p, CFIndex len, gifinfo *out)
{
    memset(out, 0, sizeof *out);
    if (len < 13 || memcmp(p, "GIF8", 4)) return;
    out->ok = YES;
    out->width = p[6] | (p[7] << 8);
    out->height = p[8] | (p[9] << 8);
    CFIndex i = 13;
    unsigned char packed = p[10];
    out->hasGlobalColorMap = (packed & 0x80) ? YES : NO;
    if (packed & 0x80) i += 3 * (1 << ((packed & 7) + 1));
    BOOL pendTrans = NO, pendDelay = NO; int pendDelayCs = 0;
    while (i < len) {
        unsigned char b = p[i];
        if (b == 0x3B) break;
        if (b == 0x21 && i + 1 < len) {
            unsigned char label = p[i + 1];
            i += 2;
            if (label == 0xF9) {
                if (i < len && p[i] == 4 && i + 5 <= len) {
                    pendTrans = (p[i + 1] & 1) ? YES : NO;
                    pendDelay = YES;
                    pendDelayCs = p[i + 2] | (p[i + 3] << 8);
                }
            } else if (label == 0xFF) {
                if (i < len && p[i] == 11 && i + 12 <= len && !memcmp(p + i + 1, "NETSCAPE2.0", 11)) {
                    /* application extension: following sub-blocks */
                    CFIndex j = i + 12;
                    while (j < len && p[j]) {
                        if (p[j] == 3 && j + 4 <= len && p[j + 1] == 1) {
                            out->hasLoop = YES;
                            out->loopCount = p[j + 2] | (p[j + 3] << 8);
                        }
                        j += 1 + p[j];
                        break; /* first sub-block carries the loop count */
                    }
                    i = j;
                    while (i < len && p[i]) i += 1 + p[i];
                    i++;
                    continue;
                }
            }
            /* skip sub-blocks */
            while (i < len && p[i]) i += 1 + p[i];
            i++;
        } else if (b == 0x2C) {
            if (i + 10 > len) break;
            if (out->frameCount < GIF_MAX_FRAMES) {
                int f = out->frameCount;
                out->frameHasRect[f] = YES;
                out->frameX[f] = p[i + 1] | (p[i + 2] << 8);
                out->frameY[f] = p[i + 3] | (p[i + 4] << 8);
                out->frameW[f] = p[i + 5] | (p[i + 6] << 8);
                out->frameH[f] = p[i + 7] | (p[i + 8] << 8);
                out->frameTrans[f] = pendTrans;
                out->frameHasDelay[f] = pendDelay;
                out->frameDelayCs[f] = pendDelayCs;
            }
            out->frameCount++;
            pendTrans = NO; pendDelay = NO;
            unsigned char ip = p[i + 9];
            i += 10;
            if (ip & 0x80) i += 3 * (1 << ((ip & 7) + 1));
            if (i < len) i++; /* LZW minimum code size */
            while (i < len && p[i]) i += 1 + p[i];
            i++;
        } else break;
    }
}

/* ---------- wrapper object ---------- */
@class _F29ImageSource;

@interface _F29ImageSource : NSObject {
    @public
    O2ImageSourceRef _src;
    CFMutableDataRef _data;
    CFDictionaryRef _options;
    BOOL _incremental;
    BOOL _final;
    unsigned _updates;
    BOOL _dirty;
    CFStringRef _sigType;
    BOOL _decodedTried;
    unsigned _decodedIndex;
    BOOL _decodedOK;
}
- (void)setData:(CFDataRef)data increment:(int)mode;
- (void)rebuild;
- (CFDictionaryRef)augmentProperties:(CFDictionaryRef)props index:(unsigned)index fileLevel:(BOOL)fileLevel;
- (CGImageRef)normalizeImage:(CGImageRef)img index:(unsigned)index;
@end

static void append_synthetic_iend_if_png(CFMutableDataRef data)
{
    CFIndex len = CFDataGetLength(data);
    static const unsigned char iend[12] = {0,0,0,0,'I','E','N','D',0xAE,0x42,0x60,0x82};
    if (len < 20) return;
    const unsigned char *p = CFDataGetBytePtr(data);
    if (memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return;
    /* Walk chunks: append only when no IEND chunk is present. A tail
       check is not reliable for every producer's framing. */
    CFIndex pos = 8;
    while (pos + 12 <= len) {
        uint32_t clen = be32(p + pos);
        if (!memcmp(p + pos + 4, "IEND", 4) && pos + 12 + (CFIndex)clen <= len) return;
        if (pos + 12 + (CFIndex)clen > len) break;
        pos += 12 + clen;
    }
    CFDataAppendBytes(data, iend, 12);
}

@implementation _F29ImageSource

- (void)dealloc
{
    [_src release];
    if (_data) CFRelease(_data);
    if (_options) CFRelease(_options);
    if (_sigType) CFRelease(_sigType);
    [super dealloc];
}

static CFStringRef sniff_type(const unsigned char *p, CFIndex len)
{
    if (len >= 12 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return CFSTR("public.png");
    if (len >= 2 && p[0] == 0xFF && p[1] == 0xD8) return CFSTR("public.jpeg");
    if (len >= 6 && !memcmp(p, "GIF8", 4)) return CFSTR("com.compuserve.gif");
    if (len >= 4 && ((p[0] == 'I' && p[1] == 'I' && p[2] == 42 && p[3] == 0) ||
                     (p[0] == 'M' && p[1] == 'M' && p[2] == 0 && p[3] == 42))) return CFSTR("public.tiff");
    if (len >= 2 && p[0] == 'B' && p[1] == 'M') return CFSTR("com.microsoft.bmp");
    return NULL;
}

- (void)setData:(CFDataRef)data increment:(int)mode
{
    /* mode: 0 = replace (WithData), 1 = append (incremental) */
    if (mode == 0) {
        if (_data) CFRelease(_data);
        _data = CFDataCreateMutable(NULL, 0);
        if (data) CFDataAppendBytes(_data, CFDataGetBytePtr(data), CFDataGetLength(data));
    } else {
        /* Incremental updates carry the entire data so far, not a delta. */
        if (!_data) _data = CFDataCreateMutable(NULL, 0);
        CFDataSetLength(_data, 0);
        if (data) CFDataAppendBytes(_data, CFDataGetBytePtr(data), CFDataGetLength(data));
        _updates++;
    }
    _dirty = YES;
    _decodedTried = NO;
    if (_sigType) { CFRelease(_sigType); _sigType = NULL; }
    if (_data && CFDataGetLength(_data) > 0) {
        CFStringRef t = sniff_type(CFDataGetBytePtr(_data), CFDataGetLength(_data));
        if (t) _sigType = CFRetain(t);
    }
}

- (void)rebuild
{
    if (!_dirty) return;
    _dirty = NO;
    [_src release]; _src = nil;
    if (!_data || CFDataGetLength(_data) == 0) return;
    CFMutableDataRef buf = CFDataCreateMutable(NULL, 0);
    CFDataAppendBytes(buf, CFDataGetBytePtr(_data), CFDataGetLength(_data));
    append_synthetic_iend_if_png(buf);
    /* Hand Onyx2D an immutable CFData: guest -copy of mutable CFData
       returns empty data through O2DataProviderCopyData. */
    CFDataRef forDecode = CFDataCreate(NULL, CFDataGetBytePtr(buf), CFDataGetLength(buf));
    CFRelease(buf);
    _src = [O2ImageSource newImageSourceWithData:forDecode options:_options];
    CFRelease(forDecode);
}

/* O2ImageSource-compatible surface (CoreGraphics entry points call these) */
- (unsigned)count
{
    [self rebuild];
    if (_incremental && !_sigType) return 0;
    if (_data) {
        apnginfo ai;
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        if (ai.ok) return ai.numFrames;
    }
    if (_src) return [_src count];
    return _sigType ? 1 : 0;
}

- (CFStringRef)type
{
    [self rebuild];
    if (_incremental && !_sigType) return nil;
    return _src ? [_src type] : _sigType;
}

- (BOOL)canDecodeAtIndex:(unsigned)index
{
    if (_decodedTried && _decodedIndex == index) return _decodedOK;
    _decodedTried = YES; _decodedIndex = index; _decodedOK = NO;
    if (_src && index < [_src count]) {
        CGImageRef img = [_src createImageAtIndex:index options:NULL];
        if (img) { _decodedOK = YES; CGImageRelease(img); }
    }
    return _decodedOK;
}

- (int)statusAtIndex:(unsigned)index
{
    [self rebuild];
    if (!_incremental) return [self status];
    if (_final && _sigType) return kCGImageStatusComplete;
    if ([self canDecodeAtIndex:index]) return kCGImageStatusComplete;
    if (_sigType) return kCGImageStatusIncomplete;
    if (_updates == 0 && (!_data || CFDataGetLength(_data) == 0)) return kCGImageStatusUnexpectedEOF;
    return kCGImageStatusReadingHeader;
}

- (int)status
{
    [self rebuild];
    if (_incremental) {
        if (!_data || CFDataGetLength(_data) == 0) return kCGImageStatusInvalidData;
        if (!_sigType) return kCGImageStatusInvalidData;
        if (_final && _src) return kCGImageStatusComplete;
        return kCGImageStatusIncomplete;
    }
    return (_src || _sigType) ? kCGImageStatusComplete : kCGImageStatusInvalidData;
}

- (CFDictionaryRef)copyPropertiesAtIndex:(unsigned)index options:(CFDictionaryRef)options
{
    [self rebuild];
    apnginfo ai; BOOL isApng = NO;
    if (_data) {
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        isApng = ai.ok;
    }
    if (!_src && !isApng) {
        if (_incremental && _sigType)
            return CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        return nil;
    }
    if (_incremental && !_final && ![self canDecodeAtIndex:(unsigned)index])
        return CFDictionaryCreate(NULL, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (isApng && index >= ai.numFrames) return nil;
    if (!isApng && index >= [_src count]) return nil;
    CFDictionaryRef base = (_src && index < [_src count]) ? [_src copyPropertiesAtIndex:index options:options] : NULL;
    CFDictionaryRef aug = [self augmentProperties:base index:index fileLevel:NO];
    if (!isApng) return aug;
    NSMutableDictionary *m = [(NSDictionary *)aug mutableCopy];
    [m setObject:[NSNumber numberWithUnsignedInt:ai.width] forKey:@"PixelWidth"];
    [m setObject:[NSNumber numberWithUnsignedInt:ai.height] forKey:@"PixelHeight"];
    [m setObject:[NSNumber numberWithInt:ai.depth] forKey:@"Depth"];
    [m setObject:((ai.ctype == 0 || ai.ctype == 4) ? @"Gray" : @"RGB") forKey:@"ColorModel"];
    [m setObject:[NSNumber numberWithBool:YES] forKey:@"HasAlpha"];
    NSMutableDictionary *pngd = [[(NSDictionary *)[m objectForKey:@"{PNG}"] mutableCopy] autorelease];
    if (!pngd) pngd = [NSMutableDictionary dictionary];
    [pngd setObject:[NSNumber numberWithInt:ai.interlace] forKey:@"InterlaceType"];
    if ((int)index < ai.frameCount && index < APNG_MAX_FRAMES) {
        double raw = apng_delay_raw(ai.frameNum[index], ai.frameDen[index]);
        [pngd setObject:[NSNumber numberWithDouble:raw] forKey:@"UnclampedDelayTime"];
        [pngd setObject:[NSNumber numberWithDouble:apng_delay_clamped(raw)] forKey:@"DelayTime"];
    }
    [m setObject:pngd forKey:@"{PNG}"];
    CFDictionaryRef result = (CFDictionaryRef)[m copy];
    [m release];
    CFRelease(aug);
    return result;
}

- (CGImageRef)createImageAtIndex:(unsigned)index options:(CFDictionaryRef)options
{
    [self rebuild];
    if (!_src) return nil;
    if (index >= [_src count]) return nil;
    CGImageRef img = [_src createImageAtIndex:index options:options];
    if (!img) return img;
    return [self normalizeImage:img index:index];
}

/* ----- property augmentation ----- */
static void apply_tiff_info(tiffinfo *ti, NSMutableDictionary *m)
{
    if (ti->hasOrientation || ti->hasXRes || ti->hasYRes || ti->hasResUnit || ti->hasCompression || ti->hasPhotometric) {
        NSMutableDictionary *td = [[(NSDictionary *)[m objectForKey:@"{TIFF}"] mutableCopy] autorelease];
        if (!td) td = [NSMutableDictionary dictionary];
        if (ti->hasOrientation) [td setObject:[NSNumber numberWithInt:ti->orientation] forKey:@"Orientation"];
        if (ti->hasResUnit) [td setObject:[NSNumber numberWithInt:ti->resUnit] forKey:@"ResolutionUnit"];
        if (ti->hasXRes) [td setObject:[NSNumber numberWithDouble:ti->xres] forKey:@"XResolution"];
        if (ti->hasYRes) [td setObject:[NSNumber numberWithDouble:ti->yres] forKey:@"YResolution"];
        if (ti->hasCompression) [td setObject:[NSNumber numberWithInt:ti->compression] forKey:@"Compression"];
        if (ti->hasPhotometric) [td setObject:[NSNumber numberWithInt:ti->photometric] forKey:@"PhotometricInterpretation"];
        [m setObject:td forKey:@"{TIFF}"];
    }
    if (ti->hasColorSpace || ti->hasPixelX || ti->hasPixelY || ti->hasExposure || ti->hasFNumber ||
        ti->hasISO || ti->hasDTO || ti->hasExifVersion || ti->hasFocal) {
        NSMutableDictionary *ed = [[(NSDictionary *)[m objectForKey:@"{Exif}"] mutableCopy] autorelease];
        if (!ed) ed = [NSMutableDictionary dictionary];
        if (ti->hasColorSpace) [ed setObject:[NSNumber numberWithInt:ti->colorSpace] forKey:@"ColorSpace"];
        if (ti->hasPixelX) [ed setObject:[NSNumber numberWithUnsignedInt:ti->pixelX] forKey:@"PixelXDimension"];
        if (ti->hasPixelY) [ed setObject:[NSNumber numberWithUnsignedInt:ti->pixelY] forKey:@"PixelYDimension"];
        if (ti->hasExposure) [ed setObject:[NSNumber numberWithDouble:ti->exposure] forKey:@"ExposureTime"];
        if (ti->hasFNumber) [ed setObject:[NSNumber numberWithDouble:ti->fnumber] forKey:@"FNumber"];
        if (ti->hasISO) [ed setObject:[NSArray arrayWithObject:[NSNumber numberWithInt:ti->iso]] forKey:@"ISOSpeedRatings"];
        if (ti->hasDTO) [ed setObject:[NSString stringWithUTF8String:ti->dto] forKey:@"DateTimeOriginal"];
        if (ti->hasExifVersion) {
            int v0 = (ti->exifVersion[0] - '0') * 10 + (ti->exifVersion[1] - '0');
            [ed setObject:[NSArray arrayWithObjects:[NSNumber numberWithInt:v0],
                [NSNumber numberWithInt:ti->exifVersion[2] - '0'],
                [NSNumber numberWithInt:ti->exifVersion[3] - '0'], nil] forKey:@"ExifVersion"];
        }
        if (ti->hasFocal) [ed setObject:[NSNumber numberWithDouble:ti->focal] forKey:@"FocalLength"];
        [m setObject:ed forKey:@"{Exif}"];
    }
    if ((ti->hasXRes || ti->hasYRes) && ti->hasResUnit && (ti->resUnit == 2 || ti->resUnit == 3)) {
        double mul = ti->resUnit == 3 ? 2.54 : 1.0;
        if (ti->hasXRes && ![m objectForKey:@"DPIWidth"])
            [m setObject:[NSNumber numberWithLongLong:lround(ti->xres * mul)] forKey:@"DPIWidth"];
        if (ti->hasYRes && ![m objectForKey:@"DPIHeight"])
            [m setObject:[NSNumber numberWithLongLong:lround(ti->yres * mul)] forKey:@"DPIHeight"];
    }
}

- (CFDictionaryRef)augmentProperties:(CFDictionaryRef)props index:(unsigned)index fileLevel:(BOOL)fileLevel
{
    if (!_data || CFDataGetLength(_data) == 0) {
        return props;
    }
    const unsigned char *bytes = CFDataGetBytePtr(_data);
    CFIndex len = CFDataGetLength(_data);
    CFStringRef type = _src ? [_src type] : nil;
    NSMutableDictionary *m = props ? [(NSDictionary *)props mutableCopy] : [NSMutableDictionary dictionary];
    /* Host omits HasAlpha when false (probe-verified for PNG/JPEG/GIF). */
    NSNumber *ha = [m objectForKey:@"HasAlpha"];
    if (ha && ![ha boolValue]) [m removeObjectForKey:@"HasAlpha"];
    if (type && [(NSString *)type isEqualToString:@"public.png"]) {
        if (fileLevel) {
            apnginfo ai; parse_apng(bytes, len, &ai);
            if (ai.ok) {
                NSMutableDictionary *pngd = [NSMutableDictionary dictionary];
                [pngd setObject:[NSNumber numberWithUnsignedInt:ai.width] forKey:@"CanvasPixelWidth"];
                [pngd setObject:[NSNumber numberWithUnsignedInt:ai.height] forKey:@"CanvasPixelHeight"];
                [pngd setObject:[NSNumber numberWithUnsignedInt:ai.numPlays] forKey:@"LoopCount"];
                NSMutableArray *fi = [NSMutableArray array];
                for (int f = 0; f < ai.frameCount && f < APNG_MAX_FRAMES; f++) {
                    double raw = apng_delay_raw(ai.frameNum[f], ai.frameDen[f]);
                    [fi addObject:[NSDictionary dictionaryWithObject:
                        [NSNumber numberWithDouble:apng_delay_clamped(raw)] forKey:@"DelayTime"]];
                }
                [pngd setObject:fi forKey:@"FrameInfo"];
                [m setObject:pngd forKey:@"{PNG}"];
            }
            goto done;
        }
        if (index != 0) goto done;
        pnginfo info; parse_png(bytes, len, &info);
        if (info.ok) {
            NSMutableDictionary *pngd = [[(NSDictionary *)[m objectForKey:@"{PNG}"] mutableCopy] autorelease];
            if (!pngd) pngd = [NSMutableDictionary dictionary];
            [pngd setObject:[NSNumber numberWithUnsignedInt:info.interlace] forKey:@"InterlaceType"];
            /* Base image properties the host reports even when the
               engine's own property dict is unavailable. */
            if (![m objectForKey:@"PixelWidth"]) [m setObject:[NSNumber numberWithUnsignedInt:info.width] forKey:@"PixelWidth"];
            if (![m objectForKey:@"PixelHeight"]) [m setObject:[NSNumber numberWithUnsignedInt:info.height] forKey:@"PixelHeight"];
            if (![m objectForKey:@"Depth"]) [m setObject:[NSNumber numberWithInt:info.depth] forKey:@"Depth"];
            if (![m objectForKey:@"ColorModel"])
                [m setObject:(info.ctype == 0 || info.ctype == 4) ? @"Gray" : @"RGB" forKey:@"ColorModel"];
            if ((info.ctype == 4 || info.ctype == 6 || info.hasTRNS) && ![m objectForKey:@"HasAlpha"])
                [m setObject:[NSNumber numberWithBool:YES] forKey:@"HasAlpha"];
            if (info.hasSRGB && ![pngd objectForKey:@"sRGBIntent"])
                [pngd setObject:[NSNumber numberWithInt:info.srgbIntent] forKey:@"sRGBIntent"];
            if (info.hasSRGB && !info.hasCHRM && ![pngd objectForKey:@"Chromaticities"]) {
                [pngd setObject:[NSArray arrayWithObjects:
                    [NSNumber numberWithDouble:0.3127], [NSNumber numberWithDouble:0.329],
                    [NSNumber numberWithDouble:0.64], [NSNumber numberWithDouble:0.33],
                    [NSNumber numberWithDouble:0.3], [NSNumber numberWithDouble:0.6],
                    [NSNumber numberWithDouble:0.15], [NSNumber numberWithDouble:0.06], nil]
                    forKey:@"Chromaticities"];
            }
            if (info.hasGama) {
                [pngd setObject:[NSNumber numberWithDouble:info.gama / 100000.0] forKey:@"Gamma"];
            } else if (info.hasSRGB) {
                [pngd setObject:[NSNumber numberWithDouble:0.45455] forKey:@"Gamma"];
            }
            if (info.hasCHRM) {
                NSMutableArray *arr = [NSMutableArray array];
                for (int i = 0; i < 8; i++) [arr addObject:[NSNumber numberWithDouble:info.chrm[i]]];
                [pngd setObject:arr forKey:@"Chromaticities"];
            }
            if (info.hasPhys && info.physUnit == 1) {
                [pngd setObject:[NSNumber numberWithUnsignedInt:info.physX] forKey:@"XPixelsPerMeter"];
                [pngd setObject:[NSNumber numberWithUnsignedInt:info.physY] forKey:@"YPixelsPerMeter"];
                long long dx = lround(info.physX * 0.0254);
                long long dy = lround(info.physY * 0.0254);
                if (![m objectForKey:@"DPIWidth"]) [m setObject:[NSNumber numberWithLongLong:dx] forKey:@"DPIWidth"];
                if (![m objectForKey:@"DPIHeight"]) [m setObject:[NSNumber numberWithLongLong:dy] forKey:@"DPIHeight"];
            }
            if ([pngd count]) [m setObject:pngd forKey:@"{PNG}"];
            if (info.ctype == 3 && ![m objectForKey:@"IsIndexed"])
                [m setObject:[NSNumber numberWithBool:YES] forKey:@"IsIndexed"];
            if ((info.hasSRGB || info.hasPLTE || info.hasGama) && ![m objectForKey:@"ProfileName"])
                [m setObject:@"sRGB IEC61966-2.1" forKey:@"ProfileName"];
            if (info.exif) {
                tiffinfo ti; parse_tiff(info.exif, info.exifLen, &ti);
                apply_tiff_info(&ti, m);
            }
        }
    } else if (type && [(NSString *)type isEqualToString:@"public.jpeg"]) {
        if (fileLevel || index != 0) goto done;
        jpeginfo info; parse_jpeg(bytes, len, &info);
        if (info.hasSOF) {
            if (![m objectForKey:@"PixelWidth"]) [m setObject:[NSNumber numberWithUnsignedInt:info.width] forKey:@"PixelWidth"];
            if (![m objectForKey:@"PixelHeight"]) [m setObject:[NSNumber numberWithUnsignedInt:info.height] forKey:@"PixelHeight"];
            if (![m objectForKey:@"Depth"]) [m setObject:[NSNumber numberWithInt:info.precision] forKey:@"Depth"];
            if (![m objectForKey:@"ColorModel"]) {
                const char *cm = info.components == 1 ? "Gray" : info.components == 3 ? "RGB" : info.components == 4 ? "CMYK" : NULL;
                if (cm) [m setObject:[NSString stringWithUTF8String:cm] forKey:@"ColorModel"];
            }
            if (info.components == 3 && ![m objectForKey:@"ProfileName"])
                [m setObject:@"sRGB IEC61966-2.1" forKey:@"ProfileName"];
        }
        if (info.hasExif) apply_tiff_info(&info.exif, m);
        if (info.hasJFIF) {
            NSMutableDictionary *jd = [[(NSDictionary *)[m objectForKey:@"{JFIF}"] mutableCopy] autorelease];
            if (!jd) jd = [NSMutableDictionary dictionary];
            NSArray *ver = [NSArray arrayWithObjects:
                [NSNumber numberWithInt:info.jfifMajor],
                [NSNumber numberWithInt:0],
                [NSNumber numberWithInt:info.jfifMinor], nil];
            [jd setObject:ver forKey:@"JFIFVersion"];
            [jd setObject:[NSNumber numberWithUnsignedInt:info.jfifX] forKey:@"XDensity"];
            [jd setObject:[NSNumber numberWithUnsignedInt:info.jfifY] forKey:@"YDensity"];
            [jd setObject:[NSNumber numberWithInt:info.jfifUnit] forKey:@"DensityUnit"];
            [m setObject:jd forKey:@"{JFIF}"];
            if (info.jfifUnit == 1) {
                if (![m objectForKey:@"DPIWidth"]) [m setObject:[NSNumber numberWithUnsignedInt:info.jfifX] forKey:@"DPIWidth"];
                if (![m objectForKey:@"DPIHeight"]) [m setObject:[NSNumber numberWithUnsignedInt:info.jfifY] forKey:@"DPIHeight"];
            }
        }
    } else if (type && [(NSString *)type isEqualToString:@"com.compuserve.gif"]) {
        gifinfo info; parse_gif(bytes, len, &info);
        if (info.ok && fileLevel) {
            NSMutableDictionary *gd = [NSMutableDictionary dictionary];
            [gd setObject:[NSNumber numberWithUnsignedInt:info.width] forKey:@"CanvasPixelWidth"];
            [gd setObject:[NSNumber numberWithUnsignedInt:info.height] forKey:@"CanvasPixelHeight"];
            [gd setObject:[NSNumber numberWithBool:info.hasGlobalColorMap] forKey:@"HasGlobalColorMap"];
            if (info.hasLoop) {
                /* host reports plays, not repeats (loop=2 -> LoopCount=3); 0 stays infinite */
                [gd setObject:[NSNumber numberWithInt:info.loopCount ? info.loopCount + 1 : 0] forKey:@"LoopCount"];
            }
            NSMutableArray *fi = [NSMutableArray array];
            for (int f = 0; f < info.frameCount && f < GIF_MAX_FRAMES; f++) {
                if (!info.frameHasDelay[f]) continue;
                double raw = info.frameDelayCs[f] / 100.0;
                double dt = raw < 0.02 ? 0.1 : raw;
                [fi addObject:[NSDictionary dictionaryWithObjectsAndKeys:
                    [NSNumber numberWithDouble:dt], @"DelayTime",
                    [NSNumber numberWithDouble:raw], @"UnclampedDelayTime", nil]];
            }
            [gd setObject:fi forKey:@"FrameInfo"];
            [m setObject:gd forKey:@"{GIF}"];
        } else if (info.ok) {
            if (![m objectForKey:@"PixelWidth"]) [m setObject:[NSNumber numberWithUnsignedInt:info.width] forKey:@"PixelWidth"];
            if (![m objectForKey:@"PixelHeight"]) [m setObject:[NSNumber numberWithUnsignedInt:info.height] forKey:@"PixelHeight"];
            if (![m objectForKey:@"Depth"]) [m setObject:[NSNumber numberWithInt:8] forKey:@"Depth"];
            if (![m objectForKey:@"ColorModel"]) [m setObject:@"RGB" forKey:@"ColorModel"];
            if (![m objectForKey:@"ProfileName"]) [m setObject:@"sRGB IEC61966-2.1" forKey:@"ProfileName"];
            if ((int)index < info.frameCount) {
                int f = (int)index;
                if (info.frameTrans[f] && ![m objectForKey:@"HasAlpha"])
                    [m setObject:[NSNumber numberWithBool:YES] forKey:@"HasAlpha"];
                if (info.frameHasDelay[f]) {
                    NSMutableDictionary *gd = [NSMutableDictionary dictionary];
                    double raw = info.frameDelayCs[f] / 100.0;
                    double dt = raw < 0.02 ? 0.1 : raw;
                    [gd setObject:[NSNumber numberWithDouble:dt] forKey:@"DelayTime"];
                    [gd setObject:[NSNumber numberWithDouble:raw] forKey:@"UnclampedDelayTime"];
                    [m setObject:gd forKey:@"{GIF}"];
                }
            }
        }
    } else if (type && [(NSString *)type isEqualToString:@"public.tiff"]) {
        if (fileLevel || index != 0) goto done;
        tiffinfo ti; parse_tiff(bytes, len, &ti);
        if (ti.hasWidth) [m setObject:[NSNumber numberWithUnsignedInt:ti.width] forKey:@"PixelWidth"];
        if (ti.hasHeight) [m setObject:[NSNumber numberWithUnsignedInt:ti.height] forKey:@"PixelHeight"];
        if (ti.hasBits) [m setObject:[NSNumber numberWithInt:ti.bits] forKey:@"Depth"];
        if (ti.hasPhotometric) [m setObject:(ti.photometric == 1 ? @"Gray" : @"RGB") forKey:@"ColorModel"];
        apply_tiff_info(&ti, m);
        if (ti.hasXRes && ti.hasResUnit) {
            double mul = ti.resUnit == 3 ? 2.54 : 1.0;
            [m setObject:[NSNumber numberWithLongLong:lround(ti.xres * mul)] forKey:@"DPIWidth"];
            [m setObject:[NSNumber numberWithLongLong:lround(ti.yres * mul)] forKey:@"DPIHeight"];
        }
    } else if (type && [(NSString *)type isEqualToString:@"com.microsoft.bmp"]) {
        if (fileLevel || index != 0) goto done;
        if (len >= 54) {
            int32_t bw = (int32_t)(bytes[18] | (bytes[19] << 8) | (bytes[20] << 16) | ((uint32_t)bytes[21] << 24));
            int32_t bh = (int32_t)(bytes[22] | (bytes[23] << 8) | (bytes[24] << 16) | ((uint32_t)bytes[25] << 24));
            uint16_t bitcount = (uint16_t)(bytes[28] | (bytes[29] << 8));
            int32_t xppm = (int32_t)(bytes[38] | (bytes[39] << 8) | (bytes[40] << 16) | ((uint32_t)bytes[41] << 24));
            int32_t yppm = (int32_t)(bytes[42] | (bytes[43] << 8) | (bytes[44] << 16) | ((uint32_t)bytes[45] << 24));
            [m setObject:[NSNumber numberWithInt:bw < 0 ? -bw : bw] forKey:@"PixelWidth"];
            [m setObject:[NSNumber numberWithInt:bh < 0 ? -bh : bh] forKey:@"PixelHeight"];
            [m setObject:[NSNumber numberWithInt:bitcount > 8 ? 8 : bitcount] forKey:@"Depth"];
            [m setObject:@"RGB" forKey:@"ColorModel"];
            if (xppm) [m setObject:[NSNumber numberWithLongLong:lround(xppm * 0.0254)] forKey:@"DPIWidth"];
            if (yppm) [m setObject:[NSNumber numberWithLongLong:lround(yppm * 0.0254)] forKey:@"DPIHeight"];
        }
    }
done:
    {
        CFDictionaryRef result = (CFDictionaryRef)[m copy];
        if (props) CFRelease(props);
        return result;
    }
}

/* ----- decoded image format normalization ----- */
static CGImageRef recreate_image(CGImageRef img, size_t bpc, size_t bpp, size_t bpr,
                                 CGColorSpaceRef cs, CGBitmapInfo info, CFDataRef bytes)
{
    CFDataRef imm = CFDataCreate(NULL, CFDataGetBytePtr(bytes), CFDataGetLength(bytes));
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(imm);
    CFRelease(imm);
    if (!dp) return img;
    CGImageRef out = CGImageCreate(CGImageGetWidth(img), CGImageGetHeight(img), bpc, bpp, bpr,
                                   cs, info, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    if (!out) return img;
    CGImageRelease(img);
    return out;
}

- (CGImageRef)normalizeImage:(CGImageRef)img index:(unsigned)index
{
    if (!_data || CFDataGetLength(_data) == 0) return img;
    const unsigned char *bytes = CFDataGetBytePtr(_data);
    CFIndex len = CFDataGetLength(_data);
    CFStringRef type = _src ? [_src type] : nil;
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    if (type && [(NSString *)type isEqualToString:@"public.png"]) {
        if (index != 0) return img;
        pnginfo info; parse_png(bytes, len, &info);
        if (!info.ok) return img;
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        if (!raw) return img;
        const unsigned char *rgba = CFDataGetBytePtr(raw);
        CFIndex rawlen = CFDataGetLength(raw);
        BOOL haveRGBA = (info.depth == 8 && rawlen >= (CFIndex)(w * h * 4));
        BOOL haveRGBA16 = (info.depth == 16 && rawlen >= (CFIndex)(w * h * 8) && CGImageGetBitsPerComponent(img) == 16);
        CGImageRef result = img;
        if (haveRGBA16 && (info.ctype == 0 || info.ctype == 2 || info.ctype == 4)) {
            CGBitmapInfo order = (CGBitmapInfo)kCGBitmapByteOrder16Host;
            if (info.ctype == 0) {
                CFMutableDataRef gray = CFDataCreateMutable(NULL, w * h * 2);
                for (size_t i = 0; i < w * h; i++) CFDataAppendBytes(gray, rgba + i * 8, 2);
                CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 16, 16, w * 2, cs, (CGBitmapInfo)(kCGImageAlphaNone | order), gray);
                CGColorSpaceRelease(cs); CFRelease(gray);
            } else if (info.ctype == 2) {
                CFMutableDataRef rgb = CFDataCreateMutable(NULL, w * h * 6);
                for (size_t i = 0; i < w * h; i++) CFDataAppendBytes(rgb, rgba + i * 8, 6);
                CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                result = recreate_image(img, 16, 48, w * 6, cs, (CGBitmapInfo)(kCGImageAlphaNone | order), rgb);
                CGColorSpaceRelease(cs); CFRelease(rgb);
            } else {
                CFMutableDataRef ga = CFDataCreateMutable(NULL, w * h * 4);
                for (size_t i = 0; i < w * h; i++) {
                    unsigned char ga2[4] = { rgba[i * 8], rgba[i * 8 + 1], rgba[i * 8 + 6], rgba[i * 8 + 7] };
                    CFDataAppendBytes(ga, ga2, 4);
                }
                CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 16, 32, w * 4, cs, (CGBitmapInfo)(kCGImageAlphaLast | order), ga);
                CGColorSpaceRelease(cs); CFRelease(ga);
            }
        } else if (info.ctype == 2 && haveRGBA) {
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            result = recreate_image(img, 8, 32, w * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, raw);
            CGColorSpaceRelease(cs);
        } else if (info.ctype == 0 && haveRGBA) {
            CFMutableDataRef gray = CFDataCreateMutable(NULL, w * h);
            for (size_t i = 0; i < w * h; i++) { unsigned char g = rgba[i * 4]; CFDataAppendBytes(gray, &g, 1); }
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
            result = recreate_image(img, 8, 8, w, cs, (CGBitmapInfo)kCGImageAlphaNone, gray);
            CGColorSpaceRelease(cs); CFRelease(gray);
        } else if (info.ctype == 4 && haveRGBA) {
            CFMutableDataRef ga = CFDataCreateMutable(NULL, w * h * 2);
            for (size_t i = 0; i < w * h; i++) { unsigned char ga2[2] = { rgba[i * 4], rgba[i * 4 + 3] }; CFDataAppendBytes(ga, ga2, 2); }
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
            result = recreate_image(img, 8, 16, w * 2, cs, (CGBitmapInfo)kCGImageAlphaLast, ga);
            CGColorSpaceRelease(cs); CFRelease(ga);
        } else if (info.ctype == 3 && haveRGBA && info.hasPLTE && info.plteCount > 0) {
            CFMutableDataRef idx = CFDataCreateMutable(NULL, w * h);
            for (size_t i = 0; i < w * h; i++) {
                unsigned char best = 0;
                for (uint32_t c = 0; c < info.plteCount; c++) {
                    if (info.plte[c * 3] == rgba[i * 4] && info.plte[c * 3 + 1] == rgba[i * 4 + 1] && info.plte[c * 3 + 2] == rgba[i * 4 + 2]) { best = (unsigned char)c; break; }
                }
                CFDataAppendBytes(idx, &best, 1);
            }
            O2ColorSpaceRef base = O2ColorSpaceCreateDeviceRGB();
            Class ics = NSClassFromString(@"O2ColorSpace_indexed");
            if (ics && base) {
                id icsObj = [[ics alloc] initWithColorSpace:base hival:(unsigned)(info.plteCount - 1) bytes:info.plte];
                if (icsObj) {
                    result = recreate_image(img, 8, 8, w, (CGColorSpaceRef)icsObj,
                                            (CGBitmapInfo)(info.hasTRNS ? kCGImageAlphaLast : kCGImageAlphaNone), idx);
                    [icsObj release];
                }
            }
            if (base) [base release];
            CFRelease(idx);
        }
        CFRelease(raw);
        return result;
    }
    if (type && [(NSString *)type isEqualToString:@"com.compuserve.gif"]) {
        gifinfo info; parse_gif(bytes, len, &info);
        if (!info.ok) return img;
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef rawOrig = prov ? CGDataProviderCopyData(prov) : NULL;
        if (!rawOrig || CFDataGetLength(rawOrig) < (CFIndex)(w * h * 4)) { if (rawOrig) CFRelease(rawOrig); return img; }
        CFMutableDataRef raw = CFDataCreateMutable(NULL, 0);
        CFDataAppendBytes(raw, CFDataGetBytePtr(rawOrig), CFDataGetLength(rawOrig));
        CFRelease(rawOrig);
        BOOL frameTransparent = ((int)index < info.frameCount) ? info.frameTrans[index] : NO;
        if (!frameTransparent && len >= 13) {
            /* Onyx2D zeroes pixels equal to the background colour index
               even without a transparency flag; the host keeps them
               opaque with the background colour. Restore them. */
            unsigned char packedLSD = bytes[10];
            unsigned char bgIndex = bytes[11];
            unsigned char bgR = 0, bgG = 0, bgB = 0;
            if ((packedLSD & 0x80) && len >= 13 + 3 * (1 << ((packedLSD & 7) + 1))) {
                const unsigned char *gct = bytes + 13 + (size_t)bgIndex * 3;
                bgR = gct[0]; bgG = gct[1]; bgB = gct[2];
            }
            unsigned char *px = (unsigned char *)CFDataGetBytePtr(raw);
            for (size_t i = 0; i < w * h; i++) {
                if (px[i * 4 + 3] == 0 && px[i * 4] == 0 && px[i * 4 + 1] == 0 && px[i * 4 + 2] == 0) {
                    px[i * 4] = bgR; px[i * 4 + 1] = bgG; px[i * 4 + 2] = bgB; px[i * 4 + 3] = 255;
                }
            }
        }
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        BOOL transparent = ((int)index < info.frameCount) ? info.frameTrans[index] : NO;
        CGBitmapInfo bi = (CGBitmapInfo)(transparent ? kCGImageAlphaLast : kCGImageAlphaNoneSkipLast);
        CGImageRef result = recreate_image(img, 8, 32, w * 4, cs, bi, raw);
        CGColorSpaceRelease(cs);
        CFRelease(raw);
        return result;
    }
    if (type && [(NSString *)type isEqualToString:@"public.tiff"]) {
        tiffinfo ti; parse_tiff(bytes, len, &ti);
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        if (!raw) return img;
        CGImageRef result = img;
        if (ti.hasPhotometric && ti.photometric == 1 && CGImageGetBitsPerPixel(img) == 32) {
            const unsigned char *src = CFDataGetBytePtr(raw);
            CFIndex srclen = CFDataGetLength(raw);
            if (srclen >= (CFIndex)(w * h * 4)) {
                CFMutableDataRef gray = CFDataCreateMutable(NULL, w * h);
                for (size_t i = 0; i < w * h; i++) CFDataAppendBytes(gray, src + i * 4, 1);
                CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 8, 8, w, cs, (CGBitmapInfo)kCGImageAlphaNone, gray);
                CGColorSpaceRelease(cs);
                CFRelease(gray);
            }
        } else if (CGImageGetAlphaInfo(img) != kCGImageAlphaNoneSkipLast) {
            result = recreate_image(img, CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                    CGImageGetBytesPerRow(img), CGImageGetColorSpace(img),
                                    (CGBitmapInfo)kCGImageAlphaNoneSkipLast, raw);
        }
        CFRelease(raw);
        return result;
    }
    if (type && [(NSString *)type isEqualToString:@"com.microsoft.bmp"]) {
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        if (!raw) return img;
        CGBitmapInfo order = (CGBitmapInfo)(CGImageGetBitmapInfo(img) & kCGBitmapByteOrderMask);
        CGImageRef result = recreate_image(img, CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                           CGImageGetBytesPerRow(img), CGImageGetColorSpace(img),
                                           (CGBitmapInfo)(kCGImageAlphaNoneSkipLast | order), raw);
        CFRelease(raw);
        return result;
    }
    return img;
}

@end

/* ---------- creation helpers ---------- */
static _F29ImageSource *new_wrapper(CFDictionaryRef options, BOOL incremental)
{
    _F29ImageSource *self = [[_F29ImageSource alloc] init];
    self->_options = options ? (CFDictionaryRef)CFRetain(options) : NULL;
    self->_incremental = incremental;
    self->_data = CFDataCreateMutable(NULL, 0);
    self->_dirty = NO;
    return self;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static BOOL f29_url_to_path(CFURLRef url, char *buf, size_t bufsize)
{
    /* CFURLCopyPath avoids the guest canonical-file-URL fast path in
       CFURLCopyFileSystemPath, which faults on CFURLCreate... URLs.
       Percent-decode so escaped paths still open. */
    if (!url) return NO;
    CFStringRef pstr = CFURLCopyPath(url);
    if (!pstr) pstr = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    if (!pstr) return NO;
    BOOL ok = CFStringGetCString(pstr, buf, bufsize, kCFStringEncodingUTF8);
    CFRelease(pstr);
    if (!ok) return NO;
    char *r = buf, *w = buf;
    while (*r) {
        int h1 = (r[0] == '%') ? hexval(r[1]) : -1;
        int h2 = (h1 >= 0) ? hexval(r[2]) : -1;
        if (h1 >= 0 && h2 >= 0) { *w++ = (char)(h1 * 16 + h2); r += 3; }
        else *w++ = *r++;
    }
    *w = 0;
    return YES;
}

static CFDataRef read_url_bytes(CFURLRef url)
{
    char pathbuf[4096];
    if (!f29_url_to_path(url, pathbuf, sizeof pathbuf)) return NULL;
    FILE *f = fopen(pathbuf, "rb");
    if (!f) return NULL;
    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    unsigned char buf[8192]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) CFDataAppendBytes(md, buf, n);
    fclose(f);
    return md;
}

/* ---------- public API ---------- */
CGImageSourceRef CGImageSourceCreateWithData(CFDataRef data, CFDictionaryRef options)
{
    _F29ImageSource *self = new_wrapper(options, NO);
    [self setData:data increment:0];
    self->_dirty = YES;
    return (CGImageSourceRef)self;
}

CGImageSourceRef CGImageSourceCreateWithDataProvider(CGDataProviderRef provider, CFDictionaryRef options)
{
    CFDataRef data = provider ? CGDataProviderCopyData(provider) : NULL;
    if (!data || CFDataGetLength(data) == 0) {
        if (data) CFRelease(data);
        return NULL;
    }
    _F29ImageSource *self = new_wrapper(options, NO);
    [self setData:data increment:0];
    if (data) CFRelease(data);
    self->_dirty = YES;
    return (CGImageSourceRef)self;
}

CGImageSourceRef CGImageSourceCreateWithURL(CFURLRef url, CFDictionaryRef options)
{
    /* Build from file bytes: the Onyx2D URL data provider crashes in
       guest Foundation (NSData initWithContentsOfURL) on this path. */
    _F29ImageSource *self = new_wrapper(options, NO);
    CFDataRef fileBytes = url ? read_url_bytes(url) : NULL;
    if (!fileBytes) {
        /* Host probe: an unreadable URL returns NULL, not an empty source. */
        [self release];
        return NULL;
    }
    [self setData:fileBytes increment:0];
    CFRelease(fileBytes);
    self->_dirty = YES;
    return (CGImageSourceRef)self;
}

CGImageSourceRef CGImageSourceCreateIncremental(CFDictionaryRef options)
{
    return (CGImageSourceRef)new_wrapper(options, YES);
}

static _F29ImageSource *as_wrapper(CGImageSourceRef src)
{
    if (!src) return nil;
    _F29ImageSource *w = (_F29ImageSource *)src;
    return [w isKindOfClass:[_F29ImageSource class]] ? w : nil;
}

void CGImageSourceUpdateData(CGImageSourceRef source, CFDataRef data, bool final)
{
    _F29ImageSource *w = as_wrapper(source);
    if (!w) return;
    [w setData:data increment:1];
    if (final) w->_final = YES;
}

void CGImageSourceUpdateDataProvider(CGImageSourceRef source, CGDataProviderRef provider, bool final)
{
    _F29ImageSource *w = as_wrapper(source);
    if (!w) return;
    CFDataRef data = provider ? CGDataProviderCopyData(provider) : NULL;
    [w setData:data increment:1];
    if (data) CFRelease(data);
    if (final) w->_final = YES;
}

CFTypeID CGImageSourceGetTypeID(void)
{
    return (CFTypeID)77; /* host-observed value */
}

static const char *const kSourceTypeIds[] = {
    "public.jpeg", "public.png", "com.compuserve.gif", "com.canon.tif-raw-image",
    "com.adobe.raw-image", "com.dxo.raw-image", "com.canon.cr2-raw-image",
    "com.canon.cr3-raw-image", "com.leafamerica.raw-image",
    "com.hasselblad.fff-raw-image", "com.hasselblad.3fr-raw-image",
    "com.nikon.raw-image", "com.nikon.nrw-raw-image", "com.nikon.nefx-raw-image",
    "com.pentax.raw-image", "com.samsung.raw-image", "com.sony.raw-image",
    "com.sony.sr2-raw-image", "com.sony.arw-raw-image", "com.sony.axr-raw-image",
    "com.epson.raw-image", "com.kodak.raw-image", "public.tiff",
    "public.jpeg-2000", "com.apple.atx", "org.khronos.astc", "org.khronos.ktx",
    "org.khronos.ktx2", "public.avci", "public.jpeg-xl", "org.nema.dicom",
    "public.avif", "public.avis", "public.heic", "public.heics", "public.heif",
    "com.canon.crw-raw-image", "com.fuji.raw-image", "com.panasonic.raw-image",
    "com.panasonic.rw2-raw-image", "com.leica.raw-image", "com.leica.rwl-raw-image",
    "com.konicaminolta.raw-image", "com.olympus.sr-raw-image",
    "com.olympus.or-raw-image", "com.olympus.raw-image", "com.phaseone.raw-image",
    "com.microsoft.ico", "com.microsoft.bmp", "com.apple.icns",
    "com.adobe.photoshop-image", "com.microsoft.cur", "com.truevision.tga-image",
    "com.ilm.openexr-image", "org.webmproject.webp", "com.sgi.sgi-image",
    "public.radiance", "public.pbm", "public.mpo-image", "public.pvr",
    "com.microsoft.dds", "com.apple.pict", NULL
};

CFArrayRef CGImageSourceCopyTypeIdentifiers(void)
{
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; kSourceTypeIds[i]; i++)
        CFArrayAppendValue(result, CFStringCreateWithCString(NULL, kSourceTypeIds[i], kCFStringEncodingUTF8));
    return result;
}

size_t CGImageSourceGetCount(CGImageSourceRef source)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w) return [w count];
    return source ? [(id)source count] : 0;
}

CFStringRef CGImageSourceGetType(CGImageSourceRef source)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w) return [w type];
    return source ? [(id)source type] : nil;
}

CFDictionaryRef CGImageSourceCopyPropertiesAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w) return [w copyPropertiesAtIndex:(unsigned)index options:options];
    return source ? [(id)source copyPropertiesAtIndex:(unsigned)index options:options] : nil;
}

CFDictionaryRef CGImageSourceCopyProperties(CGImageSourceRef source, CFDictionaryRef options)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w && w->_data && (!w->_incremental || w->_sigType)) {
        /* Host behaviour (host probe): file-level properties only. */
        CFMutableDictionaryRef m = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        long long fsz = (long long)CFDataGetLength(w->_data);
        CFNumberRef nv = CFNumberCreate(NULL, kCFNumberLongLongType, &fsz);
        CFDictionarySetValue(m, CFSTR("FileSize"), nv);
        CFRelease(nv);
        [w rebuild];
        return [w augmentProperties:(CFDictionaryRef)m index:0 fileLevel:YES];
    }
    return CGImageSourceCopyPropertiesAtIndex(source, CGImageSourceGetPrimaryImageIndex(source), options);
}

CGImageRef CGImageSourceCreateImageAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w) return [w createImageAtIndex:(unsigned)index options:options];
    return source ? [(id)source createImageAtIndex:(unsigned)index options:options] : nil;
}

static void apply_exif_orientation(CGContextRef ctx, int orient, size_t w, size_t h)
{
    switch (orient) {
        case 1: break;
        case 2: CGContextTranslateCTM(ctx, w, 0); CGContextScaleCTM(ctx, -1, 1); break;
        case 3: CGContextTranslateCTM(ctx, w, h); CGContextRotateCTM(ctx, M_PI); break;
        case 4: CGContextTranslateCTM(ctx, 0, h); CGContextScaleCTM(ctx, 1, -1); break;
        case 5: CGContextRotateCTM(ctx, -M_PI / 2); CGContextTranslateCTM(ctx, -h, 0); break;
        case 6: CGContextTranslateCTM(ctx, 0, w); CGContextRotateCTM(ctx, -M_PI / 2); break;
        case 7: CGContextTranslateCTM(ctx, h, w); CGContextRotateCTM(ctx, -M_PI / 2); CGContextScaleCTM(ctx, -1, 1); break;
        case 8: CGContextTranslateCTM(ctx, h, 0); CGContextRotateCTM(ctx, M_PI / 2); break;
    }
}

CGImageRef CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options)
{
    _F29ImageSource *w = as_wrapper(source);
    CGImageRef img = CGImageSourceCreateImageAtIndex(source, index, NULL);
    if (!img) return NULL;
    int maxpx = 0;
    BOOL always = NO, transform = NO;
    if (options) {
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(options, kCGImageSourceThumbnailMaxPixelSize);
        if (n) CFNumberGetValue(n, kCFNumberIntType, &maxpx);
        always = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailFromImageAlways) == kCFBooleanTrue;
        transform = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailWithTransform) == kCFBooleanTrue;
    }
    size_t w0 = CGImageGetWidth(img), h0 = CGImageGetHeight(img);
    int orient = 1;
    if (transform && w) {
        CFDictionaryRef p = [w copyPropertiesAtIndex:(unsigned)index options:NULL];
        if (p) {
            CFDictionaryRef td = (CFDictionaryRef)CFDictionaryGetValue(p, kCGImagePropertyTIFFDictionary);
            if (td) {
                CFNumberRef on = (CFNumberRef)CFDictionaryGetValue(td, kCGImagePropertyTIFFOrientation);
                if (on) CFNumberGetValue(on, kCFNumberIntType, &orient);
            }
            CFRelease(p);
        }
    }
    BOOL swap = (orient >= 5 && orient <= 8);
    size_t dw = swap ? h0 : w0, dh = swap ? w0 : h0;
    if (!maxpx || (!always && dw <= (size_t)maxpx && dh <= (size_t)maxpx)) {
        return img;
    }
    double scale = (double)maxpx / (double)(dw > dh ? dw : dh);
    if (scale > 1) scale = 1;
    size_t tw = (size_t)lround(dw * scale), th = (size_t)lround(dh * scale);
    if (!tw) tw = 1;
    if (!th) th = 1;
    unsigned char *buf = calloc(tw * th * 4, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = buf ? CGBitmapContextCreate(buf, tw, th, 8, tw * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big) : NULL;
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); CGImageRelease(img); return NULL; }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextSaveGState(ctx);
    CGContextScaleCTM(ctx, (CGFloat)tw / (CGFloat)dw, (CGFloat)th / (CGFloat)dh);
    apply_exif_orientation(ctx, orient, w0, h0);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w0, h0), img);
    CGContextRestoreGState(ctx);
    CGImageRef out = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    CGImageRelease(img);
    return out;
}

CGImageSourceStatus CGImageSourceGetStatus(CGImageSourceRef source)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w) return (CGImageSourceStatus)[w status];
    return source ? kCGImageStatusComplete : kCGImageStatusInvalidData;
}

CGImageSourceStatus CGImageSourceGetStatusAtIndex(CGImageSourceRef source, size_t index)
{
    _F29ImageSource *w = as_wrapper(source);
    if (w) return (CGImageSourceStatus)[w statusAtIndex:(unsigned)index];
    return source ? kCGImageStatusComplete : kCGImageStatusInvalidData;
}

size_t CGImageSourceGetPrimaryImageIndex(CGImageSourceRef source)
{
    (void)source;
    return 0;
}
