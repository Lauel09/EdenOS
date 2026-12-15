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
#import <ImageIO/CGImageMetadata.h>
#include "../../Libraries/Libsystem/eden_unimpl.h"
#include <zlib.h>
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
const CFStringRef kCGImageAuxiliaryDataTypeDepth = (CFStringRef)@"kCGImageAuxiliaryDataTypeDepth";
const CFStringRef kCGImageSourceSubsampleFactor = (CFStringRef)@"kCGImageSourceSubsampleFactor";
const CFStringRef kCGImageSourceShouldCacheImmediately = (CFStringRef)@"kCGImageSourceShouldCacheImmediately";
const CFStringRef kCGImageMetadataNamespaceExif = (CFStringRef)@"http://ns.adobe.com/exif/1.0/";
const CFStringRef kCGImageMetadataNamespaceExifAux = (CFStringRef)@"http://ns.adobe.com/exif/1.0/aux/";
const CFStringRef kCGImageMetadataNamespaceExifEX = (CFStringRef)@"http://cipa.jp/exif/1.0/";
const CFStringRef kCGImageMetadataNamespaceDublinCore = (CFStringRef)@"http://purl.org/dc/elements/1.1/";
const CFStringRef kCGImageMetadataNamespaceIPTCCore = (CFStringRef)@"http://iptc.org/std/Iptc4xmpCore/1.0/xmlns/";
const CFStringRef kCGImageMetadataNamespaceIPTCExtension = (CFStringRef)@"http://iptc.org/std/Iptc4xmpExt/2008-02-29/";
const CFStringRef kCGImageMetadataNamespacePhotoshop = (CFStringRef)@"http://ns.adobe.com/photoshop/1.0/";
const CFStringRef kCGImageMetadataNamespaceTIFF = (CFStringRef)@"http://ns.adobe.com/tiff/1.0/";
const CFStringRef kCGImageMetadataNamespaceXMPBasic = (CFStringRef)@"http://ns.adobe.com/xap/1.0/";
const CFStringRef kCGImageMetadataNamespaceXMPRights = (CFStringRef)@"http://ns.adobe.com/xap/1.0/rights/";
const CFStringRef kCGImageMetadataPrefixExif = (CFStringRef)@"exif";
const CFStringRef kCGImageMetadataPrefixExifAux = (CFStringRef)@"aux";
const CFStringRef kCGImageMetadataPrefixExifEX = (CFStringRef)@"exifEX";
const CFStringRef kCGImageMetadataPrefixDublinCore = (CFStringRef)@"dc";
const CFStringRef kCGImageMetadataPrefixIPTCCore = (CFStringRef)@"Iptc4xmpCore";
const CFStringRef kCGImageMetadataPrefixIPTCExtension = (CFStringRef)@"Iptc4xmpExt";
const CFStringRef kCGImageMetadataPrefixPhotoshop = (CFStringRef)@"photoshop";
const CFStringRef kCGImageMetadataPrefixTIFF = (CFStringRef)@"tiff";
const CFStringRef kCGImageMetadataPrefixXMPBasic = (CFStringRef)@"xmp";
const CFStringRef kCGImageMetadataPrefixXMPRights = (CFStringRef)@"xmpRights";
const CFStringRef kCGImageMetadataEnumerateRecursively = (CFStringRef)@"kCGImageMetadataEnumerateRecursively";
const CFStringRef kCFErrorDomainCGImageMetadata = (CFStringRef)@"kCFErrorDomainCGImageMetadata";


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
    /* F84: string tags, GPS, raw rationals, next IFD, strip layout */
    BOOL hasMake; char make[64];
    BOOL hasModel; char model[64];
    BOOL hasSoftware; char software[64];
    BOOL hasDateTime; char datetime_[64];
    BOOL hasArtist; char artist[64];
    BOOL hasDesc; char desc[160];
    BOOL hasCopyright; char copyright_[64];
    BOOL hasGpsVer; unsigned char gpsVer[4];
    BOOL hasLatRef; char latRef[4];
    BOOL hasLonRef; char lonRef[4];
    BOOL hasLat; double lat[3];
    BOOL hasLon; double lon[3];
    BOOL hasExpRat; uint32_t expNum, expDen;
    BOOL hasFNumRat; uint32_t fnumNum, fnumDen;
    BOOL hasFocalRat; uint32_t focalNum, focalDen;
    uint32_t nextIfd;
    BOOL hasSPP; int spp;
    BOOL hasPlanar; int planar;
    BOOL hasRPS; uint32_t rowsPerStrip;
    uint32_t stripOff[64];
    uint32_t stripBytes[64];
    int nStrips;
} tiffinfo;

static void parse_tiff_at(const unsigned char *p, uint32_t len, uint32_t ifd0, tiffinfo *out)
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
    uint32_t exifIfd = 0, gpsIfd = 0;
    for (int pass = 0; pass < 3; pass++) {
        uint32_t off = pass == 0 ? ifd0 : pass == 1 ? exifIfd : gpsIfd;
        if (off == 0 || off + 2 > len) { if (pass == 1) continue; break; }
        uint32_t n = U16(off);
        if (n > 128) break;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t e = off + 2 + i * 12;
            if (e + 12 > len) break;
            uint16_t tag = U16(e), type = U16(e + 2);
            uint32_t valoff = U32(e + 8);
            if (pass == 0 && tag == 0x8769) { exifIfd = valoff; continue; }
            if (pass == 0 && tag == 0x8825) { gpsIfd = valoff; continue; }
            if (tag == 0x0112 && type == 3) { out->hasOrientation = YES; out->orientation = U16(e + 8); }
            else if (tag == 0x011A && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasXRes = YES; out->xres = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x011B && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasYRes = YES; out->yres = d ? (double)U32(valoff) / d : 0; }
            else if (tag == 0x0128 && type == 3) { out->hasResUnit = YES; out->resUnit = U16(e + 8); }
            else if (pass == 1 && tag == 0xA001 && type == 3) { out->hasColorSpace = YES; out->colorSpace = U16(e + 8); }
            else if (pass == 1 && tag == 0xA002) { out->hasPixelX = YES; out->pixelX = valoff; }
            else if (pass == 1 && tag == 0xA003) { out->hasPixelY = YES; out->pixelY = valoff; }
            else if (tag == 0x829A && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasExposure = YES; out->exposure = d ? (double)U32(valoff) / d : 0; out->hasExpRat = YES; out->expNum = U32(valoff); out->expDen = d; }
            else if (tag == 0x829D && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasFNumber = YES; out->fnumber = d ? (double)U32(valoff) / d : 0; out->hasFNumRat = YES; out->fnumNum = U32(valoff); out->fnumDen = d; }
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
            else if (tag == 0x920A && type == 5 && valoff + 8 <= len) { uint32_t d = U32(valoff + 4); out->hasFocal = YES; out->focal = d ? (double)U32(valoff) / d : 0; out->hasFocalRat = YES; out->focalNum = U32(valoff); out->focalDen = d; }
            else if (tag == 0x0103 && type == 3) { out->hasCompression = YES; out->compression = U16(e + 8); }
            else if (tag == 0x0106 && type == 3) { out->hasPhotometric = YES; out->photometric = U16(e + 8); }
            else if (tag == 0x0100 && type == 3) { out->hasWidth = YES; out->width = U16(e + 8); }
            else if (tag == 0x0101 && type == 3) { out->hasHeight = YES; out->height = U16(e + 8); }
            else if (tag == 0x0102 && type == 3 && U32(e + 4) >= 1) {
                out->hasBits = YES;
                out->bits = U32(e + 4) <= 2 ? U16(e + 8) : (valoff < len ? U16(valoff) : U16(e + 8));
            }
            else if (pass == 0 && type == 2 && tag != 0x9003) {
                /* ASCII string tags: Make/Model/Software/DateTime/Artist/Description/Copyright */
                char *dst = NULL; size_t cap = 0; BOOL *has = NULL;
                if (tag == 0x010F) { dst = out->make; cap = sizeof out->make; has = &out->hasMake; }
                else if (tag == 0x0110) { dst = out->model; cap = sizeof out->model; has = &out->hasModel; }
                else if (tag == 0x0131) { dst = out->software; cap = sizeof out->software; has = &out->hasSoftware; }
                else if (tag == 0x0132) { dst = out->datetime_; cap = sizeof out->datetime_; has = &out->hasDateTime; }
                else if (tag == 0x013B) { dst = out->artist; cap = sizeof out->artist; has = &out->hasArtist; }
                else if (tag == 0x010E) { dst = out->desc; cap = sizeof out->desc; has = &out->hasDesc; }
                else if (tag == 0x8298) { dst = out->copyright_; cap = sizeof out->copyright_; has = &out->hasCopyright; }
                if (dst) {
                    uint32_t cnt = U32(e + 4);
                    const unsigned char *v = (cnt <= 4) ? p + e + 8 : (valoff < len ? p + valoff : NULL);
                    if (v && (cnt <= 4 || valoff < len)) {
                        uint32_t avail = (cnt <= 4) ? 4 : (len - valoff);
                        uint32_t nn = cnt < cap ? cnt : (uint32_t)cap - 1;
                        if (nn > avail) nn = avail;
                        memcpy(dst, v, nn); dst[nn] = 0;
                        while (nn > 0 && dst[nn - 1] == 0) dst[--nn] = 0;
                        *has = YES;
                    }
                }
            }
            else if (pass == 0 && (tag == 0x0111 || tag == 0x0117) && (type == 3 || type == 4)) {
                uint32_t cnt = U32(e + 4);
                const unsigned char *v = (cnt * (type == 3 ? 2 : 4) <= 4) ? p + e + 8 : (valoff < len ? p + valoff : NULL);
                if (v) {
                    uint32_t avail = (cnt * (type == 3 ? 2 : 4) <= 4) ? 4 : (len - valoff);
                    uint32_t nmax = cnt < 64 ? cnt : 64;
                    for (uint32_t k = 0; k < nmax; k++) {
                        uint32_t vo;
                        if (type == 3) { if (k * 2 + 2 > avail) break; vo = U16((uint32_t)(v - p) + k * 2); }
                        else { if (k * 4 + 4 > avail) break; vo = U32((uint32_t)(v - p) + k * 4); }
                        if (tag == 0x0111) out->stripOff[k] = vo;
                        else out->stripBytes[k] = vo;
                    }
                    if (tag == 0x0111) out->nStrips = (int)(cnt < 64 ? cnt : 64);
                }
            }
            else if (pass == 0 && tag == 0x0115 && type == 3) { out->hasSPP = YES; out->spp = U16(e + 8); }
            else if (pass == 0 && tag == 0x011C && type == 3) { out->hasPlanar = YES; out->planar = U16(e + 8); }
            else if (pass == 0 && tag == 0x0116 && (type == 3 || type == 4)) { out->hasRPS = YES; out->rowsPerStrip = (type == 3) ? U16(e + 8) : valoff; }
            else if (pass == 2 && tag == 0 && type == 1 && U32(e + 4) >= 4) {
                out->hasGpsVer = YES;
                for (int k = 0; k < 4; k++) out->gpsVer[k] = p[e + 8 + k];
            }
            else if (pass == 2 && tag == 1 && type == 2) {
                uint32_t cnt = U32(e + 4);
                const unsigned char *v = cnt <= 4 ? p + e + 8 : (valoff < len ? p + valoff : NULL);
                if (v) { uint32_t nn = cnt < 3 ? cnt : 3; memcpy(out->latRef, v, nn); out->latRef[nn] = 0; out->hasLatRef = YES; }
            }
            else if (pass == 2 && tag == 3 && type == 2) {
                uint32_t cnt = U32(e + 4);
                const unsigned char *v = cnt <= 4 ? p + e + 8 : (valoff < len ? p + valoff : NULL);
                if (v) { uint32_t nn = cnt < 3 ? cnt : 3; memcpy(out->lonRef, v, nn); out->lonRef[nn] = 0; out->hasLonRef = YES; }
            }
            else if (pass == 2 && (tag == 2 || tag == 4) && type == 5 && valoff + 24 <= len) {
                double *dst = tag == 2 ? out->lat : out->lon;
                for (int k = 0; k < 3; k++) { uint32_t d = U32(valoff + k * 8 + 4); dst[k] = d ? (double)U32(valoff + k * 8) / d : 0; }
                if (tag == 2) out->hasLat = YES; else out->hasLon = YES;
            }
        }
        if (pass == 0 && off + 2 + n * 12 + 4 <= len) out->nextIfd = U32(off + 2 + n * 12);
    }
    #undef U16
    #undef U32
}

static void parse_tiff(const unsigned char *p, uint32_t len, tiffinfo *out)
{
    if (len >= 8 && ((p[0] == 'M' && p[1] == 'M') || (p[0] == 'I' && p[1] == 'I'))) {
        int be = (p[0] == 'M');
        uint32_t first = be ? be32(p + 4) : (uint32_t)(p[4] | (p[5] << 8) | (p[6] << 16) | ((uint32_t)p[7] << 24));
        parse_tiff_at(p, len, first, out);
    } else {
        memset(out, 0, sizeof *out);
    }
}

/* Walk the IFD chain; returns page count (capped at maxOut written). */
static int parse_tiff_pages(const unsigned char *p, uint32_t len, tiffinfo *pages, int maxOut)
{
    if (len < 8 || !((p[0] == 'M' && p[1] == 'M') || (p[0] == 'I' && p[1] == 'I'))) return 0;
    int be = (p[0] == 'M');
    uint32_t off = be ? be32(p + 4) : (uint32_t)(p[4] | (p[5] << 8) | (p[6] << 16) | ((uint32_t)p[7] << 24));
    int count = 0;
    while (off && off + 2 <= len && count < 64) {
        tiffinfo ti;
        parse_tiff_at(p, len, off, &ti);
        if (pages && count < maxOut) pages[count] = ti;
        count++;
        off = ti.nextIfd;
    }
    return count;
}

/* Embedded JPEG thumbnail from IFD1 of an EXIF/TIFF header (JPEG/PNG eXIf). */
static BOOL tiff_embedded_thumb(const unsigned char *p, uint32_t len, const unsigned char **thumb, uint32_t *thumbLen)
{
    tiffinfo ti;
    parse_tiff(p, len, &ti);
    uint32_t ifd1 = ti.nextIfd;
    if (!ifd1 || ifd1 + 2 > len) return NO;
    int be = (p[0] == 'M');
    #define TU16(o) (be ? (uint16_t)(((p)[o] << 8) | (p)[(o)+1]) : (uint16_t)((p)[o] | ((p)[(o)+1] << 8)))
    #define TU32(o) (be ? be32(p + (o)) : (uint32_t)((p)[o] | ((p)[(o)+1] << 8) | ((p)[(o)+2] << 16) | ((p)[(o)+3] << 24)))
    uint32_t n = TU16(ifd1);
    if (n > 128) return NO;
    uint32_t off = 0, tlen = 0;
    BOOL hasOff = NO, hasLen = NO;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t e = ifd1 + 2 + i * 12;
        if (e + 12 > len) break;
        uint16_t tag = TU16(e), type = TU16(e + 2);
        if (tag == 0x0201) { off = (type == 3) ? TU16(e + 8) : TU32(e + 8); hasOff = YES; }
        else if (tag == 0x0202) { tlen = (type == 3) ? TU16(e + 8) : TU32(e + 8); hasLen = YES; }
    }
    #undef TU16
    #undef TU32
    if (!hasOff || !hasLen || off + 2 > len || off + tlen > len || tlen < 4) return NO;
    if (p[off] != 0xFF || p[off + 1] != 0xD8) return NO;
    *thumb = p + off;
    *thumbLen = tlen;
    return YES;
}

/* Minimal uncompressed strip TIFF page decode (8-bit samples), used for
   pages beyond the first when the engine does not surface them. */
static CGImageRef decode_tiff_page(const unsigned char *p, uint32_t len, unsigned index)
{
    tiffinfo pages[16];
    int np = parse_tiff_pages(p, len, pages, 16);
    if (np <= 0 || (int)index >= np) return NULL;
    tiffinfo *ti = &pages[index];
    if (!ti->hasWidth || !ti->hasHeight || ti->width == 0 || ti->height == 0) return NULL;
    if (ti->hasBits && ti->bits != 8) return NULL;
    if (ti->hasCompression && ti->compression != 1) return NULL;
    if (ti->hasPlanar && ti->planar == 2) return NULL;
    int spp = ti->hasSPP ? ti->spp : (ti->hasPhotometric && ti->photometric == 1 ? 1 : 3);
    if (spp < 1 || spp > 4) return NULL;
    if (!ti->nStrips) return NULL;
    uint32_t W = ti->width, H = ti->height;
    uint32_t rps = ti->hasRPS && ti->rowsPerStrip ? ti->rowsPerStrip : H;
    unsigned char *rows = calloc((size_t)W * H * spp, 1);
    if (!rows) return NULL;
    for (int s = 0; s < ti->nStrips; s++) {
        uint32_t off = ti->stripOff[s];
        uint32_t y0 = (uint32_t)s * rps;
        if (y0 >= H) break;
        uint32_t rowsHere = rps < H - y0 ? rps : H - y0;
        size_t need = (size_t)W * rowsHere * spp;
        if (off > len || need > len - off) { free(rows); return NULL; }
        memcpy(rows + (size_t)y0 * W * spp, p + off, need);
    }
    CGImageRef result = NULL;
    if (spp == 1) {
        CFDataRef imm = CFDataCreate(NULL, rows, (size_t)W * H);
        CGDataProviderRef dp = CGDataProviderCreateWithCFData(imm);
        CFRelease(imm);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
        if (dp) { result = CGImageCreate(W, H, 8, 8, W, cs, (CGBitmapInfo)kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault); CGDataProviderRelease(dp); }
        CGColorSpaceRelease(cs);
    } else {
        unsigned char *rgba = malloc((size_t)W * H * 4);
        if (rgba) {
            for (size_t i = 0; i < (size_t)W * H; i++) {
                const unsigned char *sp = rows + i * spp;
                if (spp == 2) { rgba[i*4] = rgba[i*4+1] = rgba[i*4+2] = sp[0]; rgba[i*4+3] = sp[1]; }
                else if (spp == 3) { rgba[i*4] = sp[0]; rgba[i*4+1] = sp[1]; rgba[i*4+2] = sp[2]; rgba[i*4+3] = 255; }
                else { memcpy(rgba + i * 4, sp, 4); }
            }
            CFDataRef imm = CFDataCreate(NULL, rgba, (size_t)W * H * 4);
            CGDataProviderRef dp = CGDataProviderCreateWithCFData(imm);
            CFRelease(imm);
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            CGBitmapInfo bi = (CGBitmapInfo)(spp == 4 || spp == 2 ? kCGImageAlphaLast : kCGImageAlphaNoneSkipLast);
            if (dp) { result = CGImageCreate(W, H, 8, 32, (size_t)W * 4, cs, bi, dp, NULL, false, kCGRenderingIntentDefault); CGDataProviderRelease(dp); }
            CGColorSpaceRelease(cs);
            free(rgba);
        }
    }
    free(rows);
    return result;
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
    BOOL hasICCP; const unsigned char *iccp; uint32_t iccpLen;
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
        else if (!memcmp(type, "iCCP", 4) && clen > 3) { out->hasICCP = YES; out->iccp = data; out->iccpLen = clen; }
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

/* Full APNG frame compositing (host-matched): frame rects, SOURCE/OVER
   blending and NONE/BACKGROUND/PREVIOUS disposal over a transparent
   canvas. 8-bit non-interlaced images only; anything else returns NULL
   and the caller falls back to the static decode. */
typedef struct {
    uint32_t w, h, x, y;
    int dispose, blend;
    unsigned char *zdata; size_t zlen, zcap;
} apngframe;

static BOOL apng_zappend(apngframe *f, const unsigned char *data, size_t len)
{
    if (f->zlen + len > f->zcap) {
        size_t nc = (f->zlen + len) * 2 + 64;
        unsigned char *nb = realloc(f->zdata, nc);
        if (!nb) return NO;
        f->zdata = nb; f->zcap = nc;
    }
    memcpy(f->zdata + f->zlen, data, len);
    f->zlen += len;
    return YES;
}

static CGImageRef apng_decode_image(const unsigned char *p, CFIndex len, unsigned index)
{
    if (len < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return NULL;
    uint32_t W = 0, H = 0; int depth = 0, ctype = -1, interlace = 0;
    unsigned char palette[256 * 3]; int palCount = 0;
    unsigned char trnsAlpha[256]; BOOL hasTRNS = NO; memset(trnsAlpha, 255, sizeof trnsAlpha);
    apngframe frames[64]; int nframes = 0;
    BOOL seenFcTL = NO, frame0UsesIDAT = NO, seenIDAT = NO;
    CFIndex pos = 8;
    CGImageRef result = NULL;
    unsigned char *canvas = NULL, *snapshot = NULL, *prevRow = NULL, *curRow = NULL;
    while (pos + 12 <= len) {
        uint32_t clen = be32(p + pos);
        const unsigned char *type = p + pos + 4;
        const unsigned char *data = p + pos + 8;
        if (pos + 12 + (CFIndex)clen > len) break;
        if (!memcmp(type, "IHDR", 4) && clen >= 13) {
            W = be32(data); H = be32(data + 4); depth = data[8]; ctype = data[9]; interlace = data[12];
        } else if (!memcmp(type, "PLTE", 4)) {
            palCount = clen / 3 > 256 ? 256 : (int)(clen / 3);
            memcpy(palette, data, (size_t)palCount * 3);
        } else if (!memcmp(type, "tRNS", 4) && ctype == 3) {
            uint32_t na = clen < 256 ? clen : 256;
            memcpy(trnsAlpha, data, na); hasTRNS = YES;
        } else if (!memcmp(type, "acTL", 4) && clen >= 8) {
            /* presence already established by caller */
        } else if (!memcmp(type, "fcTL", 4) && clen >= 26) {
            if (nframes < 64) {
                apngframe *f = &frames[nframes];
                memset(f, 0, sizeof *f);
                f->w = be32(data + 4); f->h = be32(data + 8);
                f->x = be32(data + 12); f->y = be32(data + 16);
                f->dispose = data[24]; f->blend = data[25];
                if (!seenFcTL && !seenIDAT) frame0UsesIDAT = YES;
                nframes++;
            }
            seenFcTL = YES;
        } else if (!memcmp(type, "IDAT", 4)) {
            seenIDAT = YES;
            if (frame0UsesIDAT && nframes == 1) apng_zappend(&frames[0], data, clen);
        } else if (!memcmp(type, "fdAT", 4) && clen >= 4) {
            if (nframes > 0) apng_zappend(&frames[nframes - 1], data + 4, clen - 4);
        } else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + clen;
    }
    int channels = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : ctype == 6 ? 4 : 0;
    if (!W || !H || depth != 8 || interlace != 0 || !channels || (int)index >= nframes) goto done;
    if (ctype == 3 && !palCount) goto done;
    canvas = calloc((size_t)W * H * 4, 1);
    snapshot = malloc((size_t)W * H * 4);
    prevRow = malloc((size_t)W * channels);
    curRow = malloc((size_t)W * channels);
    if (!canvas || !snapshot || !prevRow || !curRow) goto done;
    int prevDispose = 0; uint32_t prevX = 0, prevY = 0, prevW = 0, prevH = 0;
    for (int fi = 0; fi <= (int)index; fi++) {
        apngframe *f = &frames[fi];
        if (fi > 0) {
            if (prevDispose == 1) {
                for (uint32_t yy = prevY; yy < prevY + prevH && yy < H; yy++)
                    for (uint32_t xx = prevX; xx < prevX + prevW && xx < W; xx++)
                        memset(canvas + ((size_t)yy * W + xx) * 4, 0, 4);
            } else if (prevDispose == 2) {
                memcpy(canvas, snapshot, (size_t)W * H * 4);
            }
        }
        if (f->dispose == 2) memcpy(snapshot, canvas, (size_t)W * H * 4);
        /* decode this frame's filtered rows */
        size_t rowBytes = (size_t)f->w * channels;
        size_t need = (rowBytes + 1) * f->h;
        unsigned char *raw = malloc(need ? need : 1);
        if (!raw) goto done;
        uLongf rawLen = (uLongf)need;
        int zr = uncompress(raw, &rawLen, f->zdata, (uLong)f->zlen);
        if (zr != Z_OK) { free(raw); goto done; }
        memset(prevRow, 0, rowBytes);
        for (uint32_t yy = 0; yy < f->h; yy++) {
            const unsigned char *srcRow = raw + (size_t)yy * (rowBytes + 1);
            int filter = srcRow[0];
            const unsigned char *in = srcRow + 1;
            for (size_t i = 0; i < rowBytes; i++) {
                int a = i >= (size_t)channels ? curRow[i - channels] : 0;
                int b = prevRow[i];
                int c = i >= (size_t)channels ? prevRow[i - channels] : 0;
                int pr = 0;
                switch (filter) {
                    case 1: pr = a; break;
                    case 2: pr = b; break;
                    case 3: pr = (a + b) >> 1; break;
                    case 4: { int pp = a + b - c, pa = abs(pp - a), pb = abs(pp - b), pc = abs(pp - c);
                              pr = (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c); break; }
                    default: pr = 0; break;
                }
                curRow[i] = (unsigned char)(in[i] + pr);
            }
            uint32_t cy = f->y + yy;
            if (cy < H) {
                for (uint32_t xx = 0; xx < f->w; xx++) {
                    uint32_t cx = f->x + xx;
                    if (cx >= W) continue;
                    const unsigned char *sp = curRow + (size_t)xx * channels;
                    unsigned char rgba[4];
                    if (ctype == 0) { rgba[0] = rgba[1] = rgba[2] = sp[0]; rgba[3] = 255; }
                    else if (ctype == 4) { rgba[0] = rgba[1] = rgba[2] = sp[0]; rgba[3] = sp[1]; }
                    else if (ctype == 2) { rgba[0] = sp[0]; rgba[1] = sp[1]; rgba[2] = sp[2]; rgba[3] = 255; }
                    else if (ctype == 3) {
                        unsigned idx = sp[0];
                        if (idx >= (unsigned)palCount) { rgba[0] = rgba[1] = rgba[2] = 0; }
                        else { rgba[0] = palette[idx * 3]; rgba[1] = palette[idx * 3 + 1]; rgba[2] = palette[idx * 3 + 2]; }
                        rgba[3] = trnsAlpha[idx];
                    } else { rgba[0] = sp[0]; rgba[1] = sp[1]; rgba[2] = sp[2]; rgba[3] = sp[3]; }
                    unsigned char *dp = canvas + ((size_t)cy * W + cx) * 4;
                    if (f->blend == 1) {
                        double sa = rgba[3] / 255.0, da = dp[3] / 255.0;
                        double oa = sa + da * (1 - sa);
                        if (oa <= 0) { dp[0] = dp[1] = dp[2] = dp[3] = 0; }
                        else {
                            for (int k = 0; k < 3; k++) {
                                double oc = (rgba[k] * sa + dp[k] * da * (1 - sa)) / oa;
                                long v = lround(oc); dp[k] = (unsigned char)(v > 255 ? 255 : v < 0 ? 0 : v);
                            }
                            dp[3] = (unsigned char)lround(oa * 255);
                        }
                    } else {
                        memcpy(dp, rgba, 4);
                    }
                }
            }
            memcpy(prevRow, curRow, rowBytes);
        }
        free(raw);
        prevDispose = f->dispose; prevX = f->x; prevY = f->y; prevW = f->w; prevH = f->h;
    }
    {
        CFMutableDataRef cdata = CFDataCreateMutable(NULL, 0);
        CGColorSpaceRef cs = NULL;
        CGBitmapInfo bi = 0; size_t bpc = 8, bpp = 32, bpr = (size_t)W * 4;
        unsigned char *out = canvas;
        if (ctype == 0) {
            cs = CGColorSpaceCreateDeviceGray();
            out = malloc((size_t)W * H); bpp = 8; bpr = W;
            if (out) for (size_t i = 0; i < (size_t)W * H; i++) out[i] = canvas[i * 4];
            bi = (CGBitmapInfo)kCGImageAlphaNone;
        } else if (ctype == 4) {
            cs = CGColorSpaceCreateDeviceGray();
            out = malloc((size_t)W * H * 2); bpp = 16; bpr = (size_t)W * 2;
            if (out) for (size_t i = 0; i < (size_t)W * H; i++) { out[i * 2] = canvas[i * 4]; out[i * 2 + 1] = canvas[i * 4 + 3]; }
            bi = (CGBitmapInfo)kCGImageAlphaLast;
        } else if (ctype == 2) {
            cs = CGColorSpaceCreateDeviceRGB();
            bi = (CGBitmapInfo)kCGImageAlphaNoneSkipLast;
        } else {
            cs = CGColorSpaceCreateDeviceRGB();
            bi = (CGBitmapInfo)((ctype == 3 && !hasTRNS) ? kCGImageAlphaNoneSkipLast : kCGImageAlphaLast);
        }
        if (out && cs) {
            CFDataAppendBytes(cdata, out, bpr * H);
            CFDataRef imm = CFDataCreate(NULL, CFDataGetBytePtr(cdata), CFDataGetLength(cdata));
            CGDataProviderRef dp = CGDataProviderCreateWithCFData(imm);
            CFRelease(imm);
            if (dp) {
                result = CGImageCreate(W, H, bpc, bpp, bpr, cs, bi, dp, NULL, false, kCGRenderingIntentDefault);
                CGDataProviderRelease(dp);
            }
        }
        if (cs) CGColorSpaceRelease(cs);
        CFRelease(cdata);
        if (out && out != canvas) free(out);
    }
done:
    for (int i = 0; i < nframes; i++) free(frames[i].zdata);
    free(canvas); free(snapshot); free(prevRow); free(curRow);
    return result;
}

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
- (CFDataRef)f84RawData;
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

/* Scale an 8-bit image, preserving colour space and bitmap info.
   factor != 0: average factor x factor blocks anchored at the origin
   (host PNG subsample; remainder rows/columns dropped). */
static CGImageRef f84_scale_image(CGImageRef img, size_t tw, size_t th, size_t factor)
{
    size_t bpc = CGImageGetBitsPerComponent(img), bpp = CGImageGetBitsPerPixel(img);
    size_t sw = CGImageGetWidth(img), sh = CGImageGetHeight(img);
    if (bpc != 8 || !tw || !th || !sw || !sh) return NULL;
    if (tw > sw || th > sh) {
        size_t bytesPerPx0 = bpp / 8;
        if (!bytesPerPx0) return NULL;
        unsigned char *buf0 = calloc(tw * th * bytesPerPx0, 1);
        if (!buf0) return NULL;
        CGColorSpaceRef cs0 = CGImageGetColorSpace(img);
        CGContextRef ctx0 = CGBitmapContextCreate(buf0, tw, th, bpc, tw * bytesPerPx0, cs0, CGImageGetBitmapInfo(img));
        if (!ctx0) { free(buf0); return NULL; }
        CGContextSetInterpolationQuality(ctx0, kCGInterpolationHigh);
        CGContextSetBlendMode(ctx0, kCGBlendModeCopy);
        CGContextDrawImage(ctx0, CGRectMake(0, 0, tw, th), img);
        CGImageRef out0 = CGBitmapContextCreateImage(ctx0);
        CGContextRelease(ctx0);
        free(buf0);
        return out0;
    }
    size_t bytesPerPx = bpp / 8;
    if (!bytesPerPx) return NULL;
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    if (!rgb) return NULL;
    unsigned char *srcbuf = calloc(sw * sh * 4, 1);
    if (!srcbuf) { CGColorSpaceRelease(rgb); return NULL; }
    CGContextRef sctx = CGBitmapContextCreate(srcbuf, sw, sh, 8, sw * 4, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (!sctx) { free(srcbuf); CGColorSpaceRelease(rgb); return NULL; }
    CGContextSetBlendMode(sctx, kCGBlendModeCopy);
    CGContextDrawImage(sctx, CGRectMake(0, 0, sw, sh), img);
    CGContextRelease(sctx);
    unsigned char *boxed = calloc(tw * th * 4, 1);
    if (!boxed) { free(srcbuf); CGColorSpaceRelease(rgb); return NULL; }
    for (size_t dy = 0; dy < th; dy++) {
        size_t y0 = factor ? dy * factor : dy * sh / th;
        size_t y1 = factor ? y0 + factor : (dy + 1) * sh / th;
        if (y1 <= y0) y1 = y0 + 1;
        if (y1 > sh) y1 = sh;
        for (size_t dx = 0; dx < tw; dx++) {
            size_t x0 = factor ? dx * factor : dx * sw / tw;
            size_t x1 = factor ? x0 + factor : (dx + 1) * sw / tw;
            if (x1 <= x0) x1 = x0 + 1;
            if (x1 > sw) x1 = sw;
            unsigned sum[4] = {0, 0, 0, 0};
            size_t cnt = 0;
            for (size_t yy = y0; yy < y1; yy++)
                for (size_t xx = x0; xx < x1; xx++) {
                    const unsigned char *px = srcbuf + (yy * sw + xx) * 4;
                    for (int c = 0; c < 4; c++) sum[c] += px[c];
                    cnt++;
                }
            unsigned char *op = boxed + (dy * tw + dx) * 4;
            for (int c = 0; c < 4; c++) op[c] = (unsigned char)((sum[c] + cnt / 2) / cnt);
        }
    }
    free(srcbuf);
    /* Provider does not copy its bytes: boxed must outlive boxedImg. */
    CGDataProviderRef ndp = CGDataProviderCreateWithData(NULL, boxed, tw * th * 4, NULL);
    CGImageRef boxedImg = ndp ? CGImageCreate(tw, th, 8, 32, tw * 4, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, ndp, NULL, false, kCGRenderingIntentDefault) : NULL;
    if (ndp) CGDataProviderRelease(ndp);
    unsigned char *dstbuf = calloc(tw * th * bytesPerPx, 1);
    if (!dstbuf || !boxedImg) { free(dstbuf); free(boxed); if (boxedImg) CGImageRelease(boxedImg); CGColorSpaceRelease(rgb); return NULL; }
    CGContextRef dctx = CGBitmapContextCreate(dstbuf, tw, th, bpc, tw * bytesPerPx, cs, bi);
    if (!dctx) { free(dstbuf); CGImageRelease(boxedImg); free(boxed); CGColorSpaceRelease(rgb); return NULL; }
    CGContextSetBlendMode(dctx, kCGBlendModeCopy);
    CGContextDrawImage(dctx, CGRectMake(0, 0, tw, th), boxedImg);
    CGImageRelease(boxedImg);
    free(boxed);
    CGImageRef out = CGBitmapContextCreateImage(dctx);
    CGContextRelease(dctx);
    free(dstbuf);
    CGColorSpaceRelease(rgb);
    return out;
}

@implementation _F29ImageSource

- (CFDataRef)f84RawData
{
    [self rebuild];
    return _data ? (CFDataRef)CFRetain(_data) : NULL;
}

- (void)dealloc
{
    [_src release];
    if (_data) CFRelease(_data);
    if (_options) CFRelease(_options);
    if (_sigType) CFRelease(_sigType);
    [super dealloc];
}

static CFArrayRef g_allowableTypes = NULL;
static BOOL f84_type_allowed(CFStringRef type)
{
    if (!g_allowableTypes || CFArrayGetCount(g_allowableTypes) == 0) return YES;
    for (CFIndex i = 0; i < CFArrayGetCount(g_allowableTypes); i++)
        if (CFEqual(CFArrayGetValueAtIndex(g_allowableTypes, i), type)) return YES;
    return NO;
}

static CFStringRef sniff_type(const unsigned char *p, CFIndex len)
{
    CFStringRef t = NULL;
    if (len >= 12 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8)) t = CFSTR("public.png");
    else if (len >= 2 && p[0] == 0xFF && p[1] == 0xD8) t = CFSTR("public.jpeg");
    else if (len >= 6 && !memcmp(p, "GIF8", 4)) t = CFSTR("com.compuserve.gif");
    else if (len >= 4 && ((p[0] == 'I' && p[1] == 'I' && p[2] == 42 && p[3] == 0) ||
                     (p[0] == 'M' && p[1] == 'M' && p[2] == 0 && p[3] == 42))) t = CFSTR("public.tiff");
    else if (len >= 2 && p[0] == 'B' && p[1] == 'M') t = CFSTR("com.microsoft.bmp");
    if (t && !f84_type_allowed(t)) return NULL;
    return t;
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
        if (_sigType && [(NSString *)_sigType isEqualToString:@"public.tiff"]) {
            int np = parse_tiff_pages(CFDataGetBytePtr(_data), (uint32_t)CFDataGetLength(_data), NULL, 0);
            unsigned sc = _src ? [_src count] : 0;
            if (np > (int)sc) return (unsigned)np;
        }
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
    if (!isApng && index >= [self count]) return nil;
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
    CGImageRef img = nil;
    BOOL isApng = NO;
    if (_data) {
        apnginfo ai;
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        isApng = ai.ok;
    }
    if (isApng) {
        img = apng_decode_image(CFDataGetBytePtr(_data), CFDataGetLength(_data), index);
        if (img) return img;
    }
    if (_src && index < [_src count]) {
        /* pass options through except subsample (handled below) */
        img = [_src createImageAtIndex:index options:options];
    }
    if (!img && _data && _sigType && [(NSString *)_sigType isEqualToString:@"public.tiff"]) {
        img = decode_tiff_page(CFDataGetBytePtr(_data), (uint32_t)CFDataGetLength(_data), index);
        if (img) {
            /* host TIFF decode: RGBA NoneSkipLast via normalize path below */
            img = [self normalizeImage:img index:index];
        }
    }
    if (!img) return nil;
    if (!isApng) img = [self normalizeImage:img index:index];
    /* kCGImageSourceSubsampleFactor: JPEG 2/4/8, PNG 2/4, TIFF 2/4/8 */
    if (options) {
        CFNumberRef fn = (CFNumberRef)CFDictionaryGetValue(options, CFSTR("kCGImageSourceSubsampleFactor"));
        if (fn) {
            int factor = 0;
            CFNumberGetValue(fn, kCFNumberIntType, &factor);
            CFStringRef type = _src ? [_src type] : _sigType;
            if (!type) type = _sigType;
            BOOL allowed = NO;
            if (type && [(NSString *)type isEqualToString:@"public.jpeg"]) allowed = (factor == 2 || factor == 4 || factor == 8);
            else if (type && [(NSString *)type isEqualToString:@"public.png"]) allowed = (factor == 2 || factor == 4);
            else if (type && [(NSString *)type isEqualToString:@"public.tiff"]) allowed = (factor == 2 || factor == 4 || factor == 8);
            if (allowed && factor > 1) {
                size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
                size_t tw = w / (size_t)factor, th = h / (size_t)factor;
                if (!tw) tw = 1;
                if (!th) th = 1;
                BOOL isPng = type && [(NSString *)type isEqualToString:@"public.png"];
                CGImageRef scaled = f84_scale_image(img, tw, th, isPng ? (size_t)factor : 0);
                if (scaled) { CGImageRelease(img); img = scaled; }
            }
        }
    }
    return img;
}

/* ICC profile 'desc' text from an iCCP chunk payload (name\0, comp, zlib). */
static NSString *iccp_profile_name(const unsigned char *data, uint32_t len)
{
    uint32_t zp = 0;
    while (zp < len && data[zp]) zp++;
    if (zp + 1 >= len) return nil;
    const unsigned char *zdata = data + zp + 2; /* skip name NUL and compression byte */
    uint32_t zlen = len - zp - 2;
    unsigned char *prof = malloc(1 << 20);
    if (!prof) return nil;
    uLongf plen = 1 << 20;
    if (uncompress(prof, &plen, zdata, zlen) != Z_OK || plen < 132) { free(prof); return nil; }
    NSString *result = nil;
    uint32_t ntags = be32(prof + 128);
    for (uint32_t i = 0; i < ntags && 132 + i * 12 + 12 <= plen; i++) {
        const unsigned char *e = prof + 132 + i * 12;
        if (memcmp(e, "desc", 4)) continue;
        uint32_t off = be32(e + 4), sz = be32(e + 8);
        if (off + 8 > plen || sz < 8) continue;
        const unsigned char *t = prof + off;
        if (!memcmp(t, "mluc", 4) && sz >= 28) {
            uint32_t nrec = be32(t + 8), recsz = be32(t + 12);
            if (nrec >= 1 && recsz >= 12 && off + 28 + 12 <= plen) {
                const unsigned char *r = t + 28;
                uint32_t roff = be32(r + 8), rlen = be32(r + 4);
                if (roff + rlen <= sz && rlen >= 2) {
                    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
                    /* UTF-16BE -> UTF-8 */
                    for (uint32_t k = 0; k + 1 < rlen; k += 2) {
                        uint16_t ch = (t[roff + k] << 8) | t[roff + k + 1];
                        if (ch < 0x80) { unsigned char c = (unsigned char)ch; if (c) CFDataAppendBytes(md, &c, 1); }
                        else if (ch < 0x800) { unsigned char b2[2] = { (unsigned char)(0xC0 | (ch >> 6)), (unsigned char)(0x80 | (ch & 63)) }; CFDataAppendBytes(md, b2, 2); }
                        else { unsigned char b3[3] = { (unsigned char)(0xE0 | (ch >> 12)), (unsigned char)(0x80 | ((ch >> 6) & 63)), (unsigned char)(0x80 | (ch & 63)) }; CFDataAppendBytes(md, b3, 3); }
                    }
                    CFDataAppendBytes(md, (const unsigned char *)"", 1);
                    result = [[NSString alloc] initWithUTF8String:(const char *)CFDataGetBytePtr(md)];
                    CFRelease(md);
                }
            }
        } else if (!memcmp(t, "text", 4) && sz >= 8) {
            result = [[NSString alloc] initWithBytes:t + 8 length:sz - 8 encoding:NSASCIIStringEncoding];
        }
        break;
    }
    free(prof);
    return [result autorelease];
}

/* ----- property augmentation ----- */
static void apply_tiff_info(tiffinfo *ti, NSMutableDictionary *m)
{
    if (ti->hasOrientation || ti->hasXRes || ti->hasYRes || ti->hasResUnit || ti->hasCompression || ti->hasPhotometric ||
        ti->hasMake || ti->hasModel || ti->hasSoftware || ti->hasDateTime || ti->hasArtist || ti->hasDesc || ti->hasCopyright) {
        NSMutableDictionary *td = [[(NSDictionary *)[m objectForKey:@"{TIFF}"] mutableCopy] autorelease];
        if (!td) td = [NSMutableDictionary dictionary];
        if (ti->hasOrientation) [td setObject:[NSNumber numberWithInt:ti->orientation] forKey:@"Orientation"];
        if (ti->hasResUnit) [td setObject:[NSNumber numberWithInt:ti->resUnit] forKey:@"ResolutionUnit"];
        if (ti->hasXRes) [td setObject:[NSNumber numberWithDouble:ti->xres] forKey:@"XResolution"];
        if (ti->hasYRes) [td setObject:[NSNumber numberWithDouble:ti->yres] forKey:@"YResolution"];
        if (ti->hasCompression) [td setObject:[NSNumber numberWithInt:ti->compression] forKey:@"Compression"];
        if (ti->hasPhotometric) [td setObject:[NSNumber numberWithInt:ti->photometric] forKey:@"PhotometricInterpretation"];
        if (ti->hasMake) [td setObject:[NSString stringWithUTF8String:ti->make] forKey:@"Make"];
        if (ti->hasModel) [td setObject:[NSString stringWithUTF8String:ti->model] forKey:@"Model"];
        if (ti->hasSoftware) [td setObject:[NSString stringWithUTF8String:ti->software] forKey:@"Software"];
        if (ti->hasDateTime) [td setObject:[NSString stringWithUTF8String:ti->datetime_] forKey:@"DateTime"];
        if (ti->hasArtist) [td setObject:[NSString stringWithUTF8String:ti->artist] forKey:@"Artist"];
        if (ti->hasDesc) [td setObject:[NSString stringWithUTF8String:ti->desc] forKey:@"ImageDescription"];
        if (ti->hasCopyright) [td setObject:[NSString stringWithUTF8String:ti->copyright_] forKey:@"Copyright"];
        [m setObject:td forKey:@"{TIFF}"];
    }
    if (ti->hasOrientation && ![m objectForKey:@"Orientation"])
        [m setObject:[NSNumber numberWithInt:ti->orientation] forKey:@"Orientation"];
    if (ti->hasDesc && ![m objectForKey:@"{IPTC}"]) {
        NSMutableDictionary *ip = [NSMutableDictionary dictionary];
        [ip setObject:[NSString stringWithUTF8String:ti->desc] forKey:@"Caption/Abstract"];
        [m setObject:ip forKey:@"{IPTC}"];
    }
    if (ti->hasGpsVer || ti->hasLatRef || ti->hasLat || ti->hasLonRef || ti->hasLon) {
        NSMutableDictionary *gd = [[(NSDictionary *)[m objectForKey:@"{GPS}"] mutableCopy] autorelease];
        if (!gd) gd = [NSMutableDictionary dictionary];
        if (ti->hasGpsVer) {
            [gd setObject:[NSArray arrayWithObjects:
                [NSNumber numberWithInt:ti->gpsVer[0]], [NSNumber numberWithInt:ti->gpsVer[1]],
                [NSNumber numberWithInt:ti->gpsVer[2]], [NSNumber numberWithInt:ti->gpsVer[3]], nil]
                forKey:@"GPSVersion"];
        }
        if (ti->hasLatRef) [gd setObject:[NSString stringWithUTF8String:ti->latRef] forKey:@"LatitudeRef"];
        if (ti->hasLat) {
            char b[64]; snprintf(b, sizeof b, "%g", ti->lat[0] + ti->lat[1] / 60.0 + ti->lat[2] / 3600.0);
            [gd setObject:[NSString stringWithUTF8String:b] forKey:@"Latitude"];
        }
        if (ti->hasLonRef) [gd setObject:[NSString stringWithUTF8String:ti->lonRef] forKey:@"LongitudeRef"];
        if (ti->hasLon) {
            char b[64]; snprintf(b, sizeof b, "%g", ti->lon[0] + ti->lon[1] / 60.0 + ti->lon[2] / 3600.0);
            [gd setObject:[NSString stringWithUTF8String:b] forKey:@"Longitude"];
        }
        [m setObject:gd forKey:@"{GPS}"];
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
            if (info.hasICCP && ![m objectForKey:@"ProfileName"]) {
                NSString *pn = iccp_profile_name(info.iccp, info.iccpLen);
                if (pn) [m setObject:pn forKey:@"ProfileName"];
            }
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
        if (fileLevel) goto done;
        tiffinfo pages[16]; tiffinfo ti;
        int npages = parse_tiff_pages(bytes, (uint32_t)len, pages, 16);
        if (npages > 0 && (int)index < npages) ti = pages[index];
        else parse_tiff(bytes, len, &ti);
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
        if (!ti.hasXRes) [m removeObjectForKey:@"DPIWidth"];
        if (!ti.hasYRes) [m removeObjectForKey:@"DPIHeight"];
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

static BOOL jpeg_exif_tiff(const unsigned char *p, CFIndex len, const unsigned char **tiff, uint32_t *tiffLen)
{
    if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) return NO;
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned char marker = p[i + 1];
        if (marker == 0xFF) { i++; continue; }
        if (marker == 0xDA || marker == 0xD9) break;
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) { i += 2; continue; }
        uint32_t seglen = be16(p + i + 2);
        if (seglen < 2 || i + 2 + (CFIndex)seglen > len) break;
        uint32_t segdata = seglen - 2;
        const unsigned char *seg = p + i + 4;
        if (marker == 0xE1 && segdata >= 6 && !memcmp(seg, "Exif\0\0", 6)) {
            *tiff = seg + 6;
            *tiffLen = segdata - 6;
            return YES;
        }
        i += 2 + seglen;
    }
    return NO;
}

CGImageRef CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options)
{
    _F29ImageSource *w = as_wrapper(source);
    int maxpx = 0;
    BOOL always = NO, transform = NO;
    if (options) {
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(options, kCGImageSourceThumbnailMaxPixelSize);
        if (n) CFNumberGetValue(n, kCFNumberIntType, &maxpx);
        always = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailFromImageAlways) == kCFBooleanTrue;
        transform = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailWithTransform) == kCFBooleanTrue;
    }
    CGImageRef img = CGImageSourceCreateImageAtIndex(source, index, NULL);
    if (!img) return NULL;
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
        /* host thumbnails are RGBA NoneSkipLast even when unscaled */
        if (CGImageGetBitsPerComponent(img) == 8 && CGImageGetBitsPerPixel(img) == 32 &&
            (CGImageGetBitmapInfo(img) & kCGBitmapAlphaInfoMask) != kCGImageAlphaNoneSkipLast) {
            size_t iw = CGImageGetWidth(img), ih = CGImageGetHeight(img);
            CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
            CGContextRef rctx = rgb ? CGBitmapContextCreate(NULL, iw, ih, 8, 0, rgb, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big) : NULL;
            if (rctx) {
                CGContextSetBlendMode(rctx, kCGBlendModeCopy);
                CGContextDrawImage(rctx, CGRectMake(0, 0, iw, ih), img);
                unsigned char *rb = (unsigned char *)CGBitmapContextGetData(rctx);
                size_t rbpr = CGBitmapContextGetBytesPerRow(rctx);
                if (rb && rbpr) {
                    unsigned char *packed = calloc(iw * ih * 4, 1);
                    if (packed) {
                        for (size_t yy = 0; yy < ih; yy++)
                            memcpy(packed + yy * iw * 4, rb + yy * rbpr, iw * 4);
                        CGDataProviderRef ndp = CGDataProviderCreateWithData(NULL, packed, iw * ih * 4, NULL);
                        CGImageRef rimg = ndp ? CGImageCreate(iw, ih, 8, 32, iw * 4, rgb, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big, ndp, NULL, false, kCGRenderingIntentDefault) : NULL;
                        if (ndp) CGDataProviderRelease(ndp);
                        /* Provider does not copy: packed intentionally leaked for rimg lifetime. */
                        CGContextRelease(rctx);
                        if (rgb) CGColorSpaceRelease(rgb);
                        if (rimg) { CGImageRelease(img); return rimg; }
                    }
                }
                CGContextRelease(rctx);
            }
            if (rgb) CGColorSpaceRelease(rgb);
        }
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

void CGImageSourceRemoveCacheAtIndex(CGImageSourceRef source, size_t index)
{
    (void)index;
    _F29ImageSource *w = as_wrapper(source);
    if (w) w->_decodedTried = NO;
}

CFDictionaryRef CGImageSourceCopyAuxiliaryDataInfoAtIndex(CGImageSourceRef source, size_t index, CFStringRef auxiliaryImageDataType)
{
    (void)source; (void)index; (void)auxiliaryImageDataType;
    return NULL;
}

CFDictionaryRef CGImageSourceCopyAuxiliaryDataInfoAtIndexWithOptions(CGImageSourceRef source, size_t index, CFStringRef auxiliaryImageDataType, CFDictionaryRef options)
{
    (void)source; (void)index; (void)auxiliaryImageDataType; (void)options;
    return NULL;
}

bool CGImageSourceCanAnimate(CGImageSourceRef source)
{
    _F29ImageSource *w = as_wrapper(source);
    if (!w || !w->_data || CFDataGetLength(w->_data) == 0) return false;
    if (w->_sigType && [(NSString *)w->_sigType isEqualToString:@"com.compuserve.gif"]) return true;
    apnginfo ai;
    parse_apng(CFDataGetBytePtr(w->_data), CFDataGetLength(w->_data), &ai);
    return ai.ok ? true : false;
}

int32_t CGImageSourceSetAllowableTypes(CFArrayRef allowableTypes)
{
    if (g_allowableTypes) CFRelease(g_allowableTypes);
    g_allowableTypes = allowableTypes ? (CFArrayRef)CFRetain(allowableTypes) : NULL;
    return 0;
}

CFStringRef CGImageSourceGetTypeWithData(CFDataRef data)
{
    if (!data || CFDataGetLength(data) == 0) return NULL;
    CFStringRef t = sniff_type(CFDataGetBytePtr(data), CFDataGetLength(data));
    if (!t || !f84_type_allowed(t)) return NULL;
    return t;
}

CFStringRef CGImageSourceGetTypeWithDataProvider(CGDataProviderRef provider)
{
    if (!provider) return NULL;
    CFDataRef data = CGDataProviderCopyData(provider);
    CFStringRef t = data ? CGImageSourceGetTypeWithData(data) : NULL;
    if (data) CFRelease(data);
    return t;
}

CFStringRef CGImageSourceGetTypeWithURL(CFURLRef url)
{
    if (!url) return NULL;
    CFDataRef data = read_url_bytes(url);
    CFStringRef t = data ? CGImageSourceGetTypeWithData(data) : NULL;
    if (data) CFRelease(data);
    return t;
}

CFStringRef CGImageSourceGetTypeWithExtension(CFStringRef extension)
{
    if (!extension) return NULL;
    char buf[64];
    if (!CFStringGetCString(extension, buf, sizeof buf, kCFStringEncodingUTF8)) return NULL;
    for (char *c = buf; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
    struct { const char *ext; const char *uti; } map[] = {
        {"png", "public.png"}, {"jpg", "public.jpeg"}, {"jpeg", "public.jpeg"},
        {"gif", "com.compuserve.gif"}, {"tif", "public.tiff"}, {"tiff", "public.tiff"},
        {"bmp", "com.microsoft.bmp"}, {"heic", "public.heic"}, {"heics", "public.heics"},
        {"heif", "public.heif"}, {"avif", "public.avif"}, {"avis", "public.avis"},
        {"webp", "org.webmproject.webp"}, {"ico", "com.microsoft.ico"},
        {"icns", "com.apple.icns"}, {"pdf", "com.adobe.pdf"}, {"svg", "public.svg-image"},
        {"jxl", "public.jpeg-xl"}, {"jp2", "public.jpeg-2000"}, {"dds", "com.microsoft.dds"},
        {"tga", "com.truevision.tga-image"}, {"exr", "com.ilm.openexr-image"},
        {"hdr", "public.radiance"}, {"pbm", "public.pbm"}, {"astc", "org.khronos.astc"},
        {"ktx", "org.khronos.ktx"}, {"ktx2", "org.khronos.ktx2"}, {"dng", "com.adobe.raw-image"},
        {"cr2", "com.canon.cr2-raw-image"}, {"nef", "com.nikon.raw-image"},
        {"arw", "com.sony.arw-raw-image"}, {"orf", "com.olympus.or-raw-image"},
        {"rw2", "com.panasonic.raw-image"}, {"pef", "com.pentax.raw-image"},
        {"raf", "com.fuji.raw-image"}, {"srw", "com.samsung.raw-image"},
        {"x3f", "com.sigma.raw-image"}, {"fff", "com.hasselblad.fff-raw-image"},
        {"iiq", "com.phaseone.raw-image"}, {"rwl", "com.leica.rwl-raw-image"},
        {"dicom", "org.nema.dicom"}, {"dcm", "org.nema.dicom"}, {"mpo", "public.mpo-image"},
        {"sgi", "com.sgi.sgi-image"}, {"pvr", "public.pvr"}, {"pict", "com.apple.pict"},
        {"psd", "com.adobe.photoshop-image"}, {"cur", "com.microsoft.cur"},
        {"atx", "com.apple.atx"}, {"avci", "public.avci"},
    };
    for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
        if (!strcmp(buf, map[i].ext)) {
            CFStringRef t = CFStringCreateWithCString(NULL, map[i].uti, kCFStringEncodingUTF8);
            return t ? (CFStringRef)CFBridgingRelease(t) : NULL;
        }
    return NULL;
}

CFArrayRef CGImageSourceCopyTypeExtensions(void)
{
    static const char *const exts[] = {
        "png", "jpg", "jpeg", "gif", "tif", "tiff", "bmp", "heic", "heics", "heif",
        "avif", "avis", "webp", "ico", "icns", "pdf", "svg", "jxl", "jp2", "dds",
        "tga", "exr", "hdr", "pbm", "astc", "ktx", "ktx2", "dng", "cr2", "nef",
        "arw", "orf", "rw2", "pef", "raf", "srw", "x3f", "fff", "iiq", "rwl",
        "dicom", "dcm", "mpo", "sgi", "pvr", "pict", "psd", "cur", "atx", "avci", NULL
    };
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; exts[i]; i++) {
        CFStringRef s = CFStringCreateWithCString(NULL, exts[i], kCFStringEncodingUTF8);
        if (s) { CFArrayAppendValue(result, s); CFRelease(s); }
    }
    return result;
}

/* ---------- CGImageMetadata (subset built from parsed TIFF/EXIF) ---------- */
@interface _F84MetaTag : NSObject {
    @public
    CFStringRef _ns, _prefix, _name;
    int _type;
    CFTypeRef _value;
}
- (id)initWithNS:(CFStringRef)ns prefix:(CFStringRef)prefix name:(CFStringRef)name type:(int)type value:(CFTypeRef)value;
@end

@implementation _F84MetaTag
- (id)initWithNS:(CFStringRef)ns prefix:(CFStringRef)prefix name:(CFStringRef)name type:(int)type value:(CFTypeRef)value
{
    self = [super init];
    if (self) {
        _ns = ns ? (CFStringRef)CFRetain(ns) : NULL;
        _prefix = prefix ? (CFStringRef)CFRetain(prefix) : NULL;
        _name = name ? (CFStringRef)CFRetain(name) : NULL;
        _type = type;
        _value = value ? (CFTypeRef)CFRetain(value) : NULL;
    }
    return self;
}
- (void)dealloc
{
    if (_ns) CFRelease(_ns);
    if (_prefix) CFRelease(_prefix);
    if (_name) CFRelease(_name);
    if (_value) CFRelease(_value);
    [super dealloc];
}
@end

@interface _F84Metadata : NSObject {
    @public
    NSMutableArray *_tags;
}
@end

@implementation _F84Metadata
- (id)init
{
    self = [super init];
    if (self) _tags = [[NSMutableArray alloc] init];
    return self;
}
- (void)dealloc { [_tags release]; [super dealloc]; }
@end

static CFStringRef f84_cstr(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

static void f84_meta_add(_F84Metadata *md, CFStringRef ns, const char *prefix, const char *name, int type, CFTypeRef value)
{
    CFStringRef px = f84_cstr(prefix), nm = f84_cstr(name);
    _F84MetaTag *t = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:type value:value];
    if (px) CFRelease(px);
    if (nm) CFRelease(nm);
    if (value) CFRelease(value);
    if (t) { [md->_tags addObject:t]; [t release]; }
}

static _F84Metadata *f84_meta_from_tiffinfo(tiffinfo *ti)
{
    _F84Metadata *md = [[_F84Metadata alloc] init];
    char buf[128];
    if (ti->hasOrientation) {
        snprintf(buf, sizeof buf, "%d", ti->orientation);
        f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "Orientation", 1, f84_cstr(buf));
    }
    if (ti->hasExpRat && ti->expDen) {
        snprintf(buf, sizeof buf, "%u/%u", ti->expNum, ti->expDen);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "ExposureTime", 1, f84_cstr(buf));
    }
    if (ti->hasFNumRat && ti->fnumDen) {
        snprintf(buf, sizeof buf, "%u/%u", ti->fnumNum, ti->fnumDen);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "FNumber", 1, f84_cstr(buf));
    }
    if (ti->hasFocalRat && ti->focalDen) {
        snprintf(buf, sizeof buf, "%u/%u", ti->focalNum, ti->focalDen);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "FocalLength", 1, f84_cstr(buf));
    }
    if (ti->hasISO) {
        snprintf(buf, sizeof buf, "%d", ti->iso);
        CFStringRef subPx = f84_cstr("exif"), subNm = f84_cstr("[0]"), subVal = f84_cstr(buf);
        _F84MetaTag *sub = [[_F84MetaTag alloc] initWithNS:kCGImageMetadataNamespaceExif
            prefix:subPx name:subNm type:1 value:subVal];
        if (subPx) CFRelease(subPx);
        if (subNm) CFRelease(subNm);
        if (subVal) CFRelease(subVal);
        CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        if (sub) { CFArrayAppendValue(arr, sub); [sub release]; }
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "ISOSpeedRatings", 3, arr);
        f84_meta_add(md, kCGImageMetadataNamespaceExifEX, "exifEX", "PhotographicSensitivity", 1, f84_cstr(buf));
    }
    if (ti->hasExifVersion) {
        char vb[5] = { (char)ti->exifVersion[0], (char)ti->exifVersion[1], (char)ti->exifVersion[2], (char)ti->exifVersion[3], 0 };
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "ExifVersion", 1, f84_cstr(vb));
    }
    if (ti->hasDTO) {
        char vb[64]; snprintf(vb, sizeof vb, "%s", ti->dto);
        for (int i = 0; vb[i] && i < 10; i++) if (vb[i] == ':') vb[i] = '-';
        if (vb[10] == ' ') vb[10] = 'T';
        f84_meta_add(md, kCGImageMetadataNamespacePhotoshop, "photoshop", "DateCreated", 1, f84_cstr(vb));
    }
    return md;
}

static _F84MetaTag *as_tag(CGImageMetadataTagRef tag)
{
    if (!tag) return nil;
    id t = (id)tag;
    return [t isKindOfClass:[_F84MetaTag class]] ? (_F84MetaTag *)t : nil;
}
static _F84Metadata *as_meta(CGImageMetadataRef md)
{
    if (!md) return nil;
    id m = (id)md;
    return [m isKindOfClass:[_F84Metadata class]] ? (_F84Metadata *)m : nil;
}

CGImageMetadataRef CGImageSourceCopyMetadataAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options)
{
    (void)options;
    _F29ImageSource *w = as_wrapper(source);
    if (!w) return NULL;
    [w rebuild];
    if (index >= [w count]) return NULL;
    tiffinfo ti;
    memset(&ti, 0, sizeof ti);
    if ((int)index < 64 && w->_data && CFDataGetLength(w->_data) > 0) {
        const unsigned char *bytes = CFDataGetBytePtr(w->_data);
        CFIndex len = CFDataGetLength(w->_data);
        CFStringRef type = w->_src ? [w->_src type] : w->_sigType;
        if (type && [(NSString *)type isEqualToString:@"public.jpeg"]) {
            jpeginfo ji; parse_jpeg(bytes, len, &ji);
            if (ji.hasExif) ti = ji.exif;
        } else if (type && [(NSString *)type isEqualToString:@"public.png"]) {
            pnginfo pi; parse_png(bytes, len, &pi);
            if (index == 0 && pi.exif) parse_tiff(pi.exif, pi.exifLen, &ti);
        } else if (type && [(NSString *)type isEqualToString:@"public.tiff"]) {
            tiffinfo pages[16];
            int np = parse_tiff_pages(bytes, (uint32_t)len, pages, 16);
            if (np > 0 && (int)index < np) ti = pages[index];
        }
    }
    return (CGImageMetadataRef)f84_meta_from_tiffinfo(&ti);
}

CFTypeID CGImageMetadataGetTypeID(void)
{
    static CFTypeID tid = 0;
    if (!tid) { id o = [[_F84Metadata alloc] init]; tid = CFGetTypeID((CFTypeRef)o); [o release]; }
    return tid;
}
CFTypeID CGImageMetadataTagGetTypeID(void)
{
    static CFTypeID tid = 0;
    if (!tid) {
        CFStringRef ns = (CFStringRef)@"x", px = (CFStringRef)@"x", nm = (CFStringRef)@"x", vv = (CFStringRef)@"x";
        id o = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:1 value:vv];
        tid = CFGetTypeID((CFTypeRef)o);
        [o release];
    }
    return tid;
}

CGMutableImageMetadataRef CGImageMetadataCreateMutable(void)
{
    return (CGMutableImageMetadataRef)[[_F84Metadata alloc] init];
}

CGMutableImageMetadataRef CGImageMetadataCreateMutableCopy(CGImageMetadataRef metadata)
{
    _F84Metadata *src = as_meta(metadata);
    if (!src) return NULL;
    _F84Metadata *copy = [[_F84Metadata alloc] init];
    [copy->_tags addObjectsFromArray:src->_tags];
    return (CGMutableImageMetadataRef)copy;
}

CFArrayRef CGImageMetadataCopyTags(CGImageMetadataRef metadata)
{
    _F84Metadata *md = as_meta(metadata);
    if (!md) return NULL;
    return (CFArrayRef)[md->_tags copy];
}

CGImageMetadataTagRef CGImageMetadataTagCreate(CFStringRef xmlns, CFStringRef prefix, CFStringRef name, CGImageMetadataType type, CFTypeRef value)
{
    return (CGImageMetadataTagRef)[[_F84MetaTag alloc] initWithNS:xmlns prefix:prefix name:name type:(int)type value:value];
}

CFStringRef CGImageMetadataTagCopyNamespace(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    return (t && t->_ns) ? (CFStringRef)CFRetain(t->_ns) : NULL;
}
CFStringRef CGImageMetadataTagCopyPrefix(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    return (t && t->_prefix) ? (CFStringRef)CFRetain(t->_prefix) : NULL;
}
CFStringRef CGImageMetadataTagCopyName(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    return (t && t->_name) ? (CFStringRef)CFRetain(t->_name) : NULL;
}
CFTypeRef CGImageMetadataTagCopyValue(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    return (t && t->_value) ? (CFTypeRef)CFRetain(t->_value) : NULL;
}
CGImageMetadataType CGImageMetadataTagGetType(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    return t ? (CGImageMetadataType)t->_type : kCGImageMetadataTypeInvalid;
}
CFArrayRef CGImageMetadataTagCopyQualifiers(CGImageMetadataTagRef tag)
{
    (void)tag;
    return NULL;
}

CGImageMetadataTagRef CGImageMetadataCopyTagMatchingImageProperty(CGImageMetadataRef metadata, CFStringRef dictionaryName, CFStringRef propertyName)
{
    _F84Metadata *md = as_meta(metadata);
    if (!md || !dictionaryName || !propertyName) return NULL;
    char dict[64] = "";
    CFStringGetCString(dictionaryName, dict, sizeof dict, kCFStringEncodingUTF8);
    char wantPrefix[64] = "";
    const char *d = dict;
    if (d[0] == '{') d++;
    size_t dl = strlen(d);
    if (dl && d[dl - 1] == '}') dl--;
    if (dl >= sizeof wantPrefix) dl = sizeof wantPrefix - 1;
    memcpy(wantPrefix, d, dl); wantPrefix[dl] = 0;
    for (char *c = wantPrefix; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
    for (_F84MetaTag *t in md->_tags) {
        if (!t->_prefix || !t->_name) continue;
        char pb[64] = "", nb[128] = "";
        CFStringGetCString(t->_prefix, pb, sizeof pb, kCFStringEncodingUTF8);
        for (char *c = pb; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
        CFStringGetCString(t->_name, nb, sizeof nb, kCFStringEncodingUTF8);
        char prop[128] = "";
        CFStringGetCString(propertyName, prop, sizeof prop, kCFStringEncodingUTF8);
        if (!strcmp(pb, wantPrefix) && !strcmp(nb, prop)) return (CGImageMetadataTagRef)CFRetain(t);
    }
    return NULL;
}

void CGImageMetadataEnumerateTagsUsingBlock(CGImageMetadataRef metadata, CFStringRef rootPath, CFDictionaryRef options, CGImageMetadataTagBlock block)
{
    (void)rootPath; (void)options;
    _F84Metadata *md = as_meta(metadata);
    if (!md || !block) return;
    for (_F84MetaTag *t in md->_tags) {
        char pb[64] = "", nb[128] = "", path[256];
        if (t->_prefix) CFStringGetCString(t->_prefix, pb, sizeof pb, kCFStringEncodingUTF8);
        if (t->_name) CFStringGetCString(t->_name, nb, sizeof nb, kCFStringEncodingUTF8);
        snprintf(path, sizeof path, "%s:%s", pb, nb);
        CFStringRef ps = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
        BOOL keep = block(ps, (CGImageMetadataTagRef)t);
        if (ps) CFRelease(ps);
        if (!keep) break;
    }
}

static void f84_rational_str(double v, char *buf, size_t cap)
{
    if (v <= 0) { snprintf(buf, cap, "0/1"); return; }
    for (int den = 1; den <= 1000; den++) {
        double num = v * den;
        long rn = lround(num);
        if (rn >= 0 && fabs(num - rn) < 1e-6) { snprintf(buf, cap, "%ld/%d", rn, den); return; }
    }
    snprintf(buf, cap, "%g/1", v);
}

CGImageMetadataRef CGImageMetadataCreateFromMetadataProperties(CFDictionaryRef properties)
{
    _F84Metadata *md = [[_F84Metadata alloc] init];
    if (!properties) return (CGImageMetadataRef)md;
    char buf[128];
    CFDictionaryRef tiffd = (CFDictionaryRef)CFDictionaryGetValue(properties, CFSTR("{TIFF}"));
    if (tiffd) {
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(tiffd, CFSTR("Orientation"));
        if (n) { int v = 0; CFNumberGetValue(n, kCFNumberIntType, &v);
            snprintf(buf, sizeof buf, "%d", v);
            f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "Orientation", 1, f84_cstr(buf)); }
    }
    CFDictionaryRef exifd = (CFDictionaryRef)CFDictionaryGetValue(properties, CFSTR("{Exif}"));
    if (exifd) {
        struct { const char *key; const char *tag; } rats[] = {
            {"ExposureTime", "ExposureTime"}, {"FNumber", "FNumber"}, {"FocalLength", "FocalLength"}};
        for (unsigned i = 0; i < sizeof rats / sizeof rats[0]; i++) {
            CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(exifd, CFStringCreateWithCString(NULL, rats[i].key, kCFStringEncodingUTF8));
            if (n) { double v = 0; CFNumberGetValue(n, kCFNumberDoubleType, &v);
                f84_rational_str(v, buf, sizeof buf);
                f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", rats[i].tag, 1, f84_cstr(buf)); }
        }
        CFArrayRef iso = (CFArrayRef)CFDictionaryGetValue(exifd, CFSTR("ISOSpeedRatings"));
        if (iso && CFArrayGetCount(iso) > 0) {
            CFNumberRef n = (CFNumberRef)CFArrayGetValueAtIndex(iso, 0);
            int v = 0; if (n) CFNumberGetValue(n, kCFNumberIntType, &v);
            snprintf(buf, sizeof buf, "%d", v);
            CFStringRef subPx = f84_cstr("exif"), subNm = f84_cstr("[0]"), subVal = f84_cstr(buf);
            _F84MetaTag *sub = [[_F84MetaTag alloc] initWithNS:kCGImageMetadataNamespaceExif
                prefix:subPx name:subNm type:1 value:subVal];
            if (subPx) CFRelease(subPx);
            if (subNm) CFRelease(subNm);
            if (subVal) CFRelease(subVal);
            CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
            if (sub) { CFArrayAppendValue(arr, sub); [sub release]; }
            f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "ISOSpeedRatings", 3, arr);
            f84_meta_add(md, kCGImageMetadataNamespaceExifEX, "exifEX", "PhotographicSensitivity", 1, f84_cstr(buf));
        }
        CFStringRef dto = (CFStringRef)CFDictionaryGetValue(exifd, CFSTR("DateTimeOriginal"));
        if (dto) {
            char vb[64] = "";
            CFStringGetCString(dto, vb, sizeof vb, kCFStringEncodingUTF8);
            f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "DateTimeOriginal", 1, f84_cstr(vb));
            char pb[64]; snprintf(pb, sizeof pb, "%s", vb);
            for (int i = 0; pb[i] && i < 10; i++) if (pb[i] == ':') pb[i] = '-';
            if (pb[10] == ' ') pb[10] = 'T';
            f84_meta_add(md, kCGImageMetadataNamespacePhotoshop, "photoshop", "DateCreated", 1, f84_cstr(pb));
        }
        CFArrayRef ev = (CFArrayRef)CFDictionaryGetValue(exifd, CFSTR("ExifVersion"));
        if (ev && CFArrayGetCount(ev) > 0) {
            char vb[16]; int o = 0;
            if (CFArrayGetCount(ev) == 3) vb[o++] = '0';
            for (CFIndex i = 0; i < CFArrayGetCount(ev) && o < 14; i++) {
                CFNumberRef n = (CFNumberRef)CFArrayGetValueAtIndex(ev, i);
                int v = 0; if (n) CFNumberGetValue(n, kCFNumberIntType, &v);
                if (v >= 0 && v <= 9) vb[o++] = (char)('0' + v);
            }
            vb[o] = 0;
            f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "ExifVersion", 1, f84_cstr(vb));
        }
    }
    return (CGImageMetadataRef)md;
}

/* Unimplemented metadata mutation/XMP surface: logged, host-shaped nulls. */
CGImageMetadataTagRef CGImageMetadataCopyTagWithPath(CGImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path)
{
    (void)metadata; (void)parent; (void)path;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataCopyTagWithPath);
    return NULL;
}
CFStringRef CGImageMetadataCopyStringValueWithPath(CGImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path)
{
    (void)metadata; (void)parent; (void)path;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataCopyStringValueWithPath);
    return NULL;
}
bool CGImageMetadataRegisterNamespaceForPrefix(CGMutableImageMetadataRef metadata, CFStringRef xmlns, CFStringRef prefix, CFErrorRef *err)
{
    (void)metadata; (void)xmlns; (void)prefix; (void)err;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataRegisterNamespaceForPrefix);
    return false;
}
bool CGImageMetadataSetTagWithPath(CGMutableImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path, CGImageMetadataTagRef tag)
{
    (void)metadata; (void)parent; (void)path; (void)tag;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataSetTagWithPath);
    return false;
}
bool CGImageMetadataSetValueWithPath(CGMutableImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path, CFTypeRef value)
{
    (void)metadata; (void)parent; (void)path; (void)value;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataSetValueWithPath);
    return false;
}
bool CGImageMetadataSetValueMatchingImageProperty(CGMutableImageMetadataRef metadata, CFStringRef dictionaryName, CFStringRef propertyName, CFTypeRef value)
{
    (void)metadata; (void)dictionaryName; (void)propertyName; (void)value;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataSetValueMatchingImageProperty);
    return false;
}
bool CGImageMetadataRemoveTagWithPath(CGMutableImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path)
{
    (void)metadata; (void)parent; (void)path;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataRemoveTagWithPath);
    return false;
}
CFDataRef CGImageMetadataCreateXMPData(CGImageMetadataRef metadata, CFDictionaryRef options)
{
    (void)metadata; (void)options;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataCreateXMPData);
    return NULL;
}
CGImageMetadataRef CGImageMetadataCreateFromXMPData(CFDataRef data)
{
    (void)data;
    EDEN_UNIMPL_LOG("ImageIO", CGImageMetadataCreateFromXMPData);
    return NULL;
}
