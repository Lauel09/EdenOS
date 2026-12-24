/* SPDX-License-Identifier: MPL-2.0 */
/* ImageIO-owned CGImageSource entry points. The decode engine is Onyx2D
   (the same code CoreGraphics delegates to); this wrapper owns the
   ImageIO surface: incremental sources, data-provider sources, source
   type identifiers, and property augmentation the host ImageIO reports
   (PNG pHYs/gAMA/{TIFF}, JPEG {JFIF}, GIF canvas/{GIF}) plus decoded
   image format normalization (PNG colour type, GIF transparency). */
#import <ImageIO/CGImageSource.h>
#import <ImageIO/CGImageProperties.h>
#import "IIOCodecs.h"
#import "IIOExifParser.h"
#import "IIOIptcParser.h"
#import "IIOXmpMetadata.h"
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
#import <Onyx2D/O2DataProvider.h>
#import <ImageIO/CGImageMetadata.h>
#include "../../Libraries/Libsystem/eden_unimpl.h"
#include "F151AdobePNGProfile.h"
#include "CGImageSourceICNS.h"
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
    BOOL hasExtra; int extra;
    BOOL hasPlanar; int planar;
    BOOL hasRPS; uint32_t rowsPerStrip;
    uint32_t stripOff[64];
    uint32_t stripBytes[64];
    int nStrips;
    BOOL hasICC; const unsigned char *icc; uint32_t iccLen;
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
            else if (tag == 0x0100 && (type == 3 || type == 4)) { out->hasWidth = YES; out->width = (type == 3) ? U16(e + 8) : valoff; }
            else if (tag == 0x0101 && (type == 3 || type == 4)) { out->hasHeight = YES; out->height = (type == 3) ? U16(e + 8) : valoff; }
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
            else if (pass == 0 && tag == 0x0152 && type == 3) { out->hasExtra = YES; out->extra = U16(e + 8); }
            else if (pass == 0 && tag == 0x011C && type == 3) { out->hasPlanar = YES; out->planar = U16(e + 8); }
            else if (pass == 0 && tag == 0x8773 && (type == 7 || type == 1)) {
                uint32_t cnt = U32(e + 4);
                if (valoff + cnt <= len && cnt > 0) { out->hasICC = YES; out->icc = p + valoff; out->iccLen = cnt; }
            }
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
    const unsigned char *xmp; uint32_t xmpLen;
    BOOL hasICCP; const unsigned char *iccp; uint32_t iccpLen;
    BOOL hasCICP; uint8_t cicp[4];
} pnginfo;

/* Uncompressed profile from an iCCP payload (name NUL, method, zlib data). */
static unsigned char *iccp_profile_data(const unsigned char *data, uint32_t len, size_t *outLen)
{
    uint32_t zp = 0;
    while (zp < len && data[zp]) zp++;
    if (zp + 1 >= len) return NULL;
    const unsigned char *zdata = data + zp + 2;
    uint32_t zlen = len - zp - 2;
    unsigned char *prof = malloc(1 << 20);
    if (!prof) return NULL;
    uLongf plen = 1 << 20;
    if (uncompress(prof, &plen, zdata, zlen) != Z_OK || plen < 128) { free(prof); return NULL; }
    *outLen = plen;
    return prof;
}

static CGColorSpaceRef iccColorSpace(const unsigned char *prof, size_t len)
{
    if (prof == NULL || len < 128) return NULL;
    /* Host: the compact Adobe RGB profile that PNG writers embed resolves to
       the named AdobeRGB1998 space, whose ICC data is the 560-byte profile. */
    if (len == sizeof kF151AdobePNGProfile && memcmp(prof, kF151AdobePNGProfile, len) == 0)
        return CGColorSpaceCreateWithName(kCGColorSpaceAdobeRGB1998);
    CFDataRef d = CFDataCreate(NULL, prof, (CFIndex)len);
    CGColorSpaceRef cs = d ? CGColorSpaceCreateWithICCData(d) : NULL;
    if (d) CFRelease(d);
    return cs;
}

static CGColorSpaceRef iccpColorSpace(const unsigned char *data, uint32_t len)
{
    size_t plen = 0;
    unsigned char *prof = iccp_profile_data(data, len, &plen);
    if (!prof) return NULL;
    CGColorSpaceRef cs = iccColorSpace(prof, plen);
    free(prof);
    return cs;
}

/* Resolve PNG cICP (Coding-Independent Code Points, ISO/IEC 23091-4 / PNG 3rd Ed.)
   chunk to a named CGColorSpaceRef.  Per spec, cICP takes precedence over iCCP,
   sRGB, gAMA, and cHRM when present. */
static CGColorSpaceRef png_cicp_space(const uint8_t cicp[4], BOOL gray)
{
    if (gray) return NULL;
    uint8_t primaries = cicp[0];
    uint8_t transfer = cicp[1];
    uint8_t matrix = cicp[2];
    uint8_t fullRange = cicp[3];
    if (matrix != 0 || fullRange != 1) return NULL;

    CFStringRef name = NULL;
    if (primaries == 12 && transfer == 13) name = kCGColorSpaceDisplayP3;
    else if (primaries == 1 && transfer == 13) name = kCGColorSpaceSRGB;
    else if (primaries == 9 && transfer == 16) name = kCGColorSpaceITUR_2100_PQ;
    else if (primaries == 9 && transfer == 18) name = kCGColorSpaceITUR_2100_HLG;
    else if (primaries == 9 && (transfer == 14 || transfer == 15)) name = kCGColorSpaceITUR_2020;
    else if (primaries == 12 && transfer == 16) name = kCGColorSpaceDisplayP3_PQ;
    else if (primaries == 12 && transfer == 18) name = kCGColorSpaceDisplayP3_HLG;
    else if (primaries == 1 && transfer == 1) name = kCGColorSpaceITUR_709;
    else if (primaries == 1 && transfer == 8) name = kCGColorSpaceLinearSRGB;
    else if (primaries == 12 && transfer == 8) name = kCGColorSpaceLinearDisplayP3;

    return name != NULL ? CGColorSpaceCreateWithName(name) : NULL;
}

/* The cICP or iCCP space only when its model fits the decoded samples; a
   profile with the wrong model would describe the bitmap wrongly. */
static CGColorSpaceRef png_icc_space(const pnginfo *info, BOOL gray)
{
    if (info->hasCICP) {
        CGColorSpaceRef cicpCS = png_cicp_space(info->cicp, gray);
        if (cicpCS != NULL) return cicpCS;
    }
    if (!info->hasICCP || info->iccp == NULL) return NULL;
    CGColorSpaceRef cs = iccpColorSpace(info->iccp, info->iccpLen);
    if (cs == NULL) return NULL;
    CGColorSpaceModel want = gray ? kCGColorSpaceModelMonochrome : kCGColorSpaceModelRGB;
    if (CGColorSpaceGetModel(cs) != want) { CGColorSpaceRelease(cs); return NULL; }
    return cs;
}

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
        /* XMP lives in an uncompressed iTXt with the Adobe keyword. */
        else if (!memcmp(type, "iTXt", 4) && clen > 22 && !memcmp(data, "XML:com.adobe.xmp", 17) && data[17] == 0 && data[18] == 0)
            { out->xmp = data + 22; out->xmpLen = clen - 22; }
        else if (!memcmp(type, "iCCP", 4) && clen > 3) { out->hasICCP = YES; out->iccp = data; out->iccpLen = clen; }
        else if (!memcmp(type, "cICP", 4) && clen == 4) { out->hasCICP = YES; memcpy(out->cicp, data, 4); }
        else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + clen;
    }
}

static BOOL apng_frame_closed(const unsigned char *p, CFIndex len, unsigned index)
{
    if (len < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) return NO;
    CFIndex pos = 8; unsigned fctlSeen = 0;
    while (pos + 12 <= len) {
        uint32_t clen = be32(p + pos);
        const unsigned char *type = p + pos + 4;
        if (pos + 12 + (CFIndex)clen > len) break;
        if (!memcmp(type, "fcTL", 4) && clen >= 26) fctlSeen++;
        else if (!memcmp(type, "IEND", 4)) return YES;
        pos += 12 + clen;
    }
    /* Host keeps frame k incomplete until the next frame's fcTL (or IEND)
       proves its data ended. */
    return fctlSeen > index + 1;
}

/* ---------- APNG (animated PNG) ---------- */
#define APNG_MAX_FRAMES 128
typedef struct {
    BOOL ok;
    /* Host sequence-number rule: an fcTL whose sequence number exceeds the
       number of fcTL+fdAT chunks before it collapses the animation to one
       frame (count 1); a bad fdAT sequence only loses that frame's data. */
    BOOL fatal;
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
    uint32_t seqChunks = 0, seqNext = 0;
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
            uint32_t seq = be32(data);
            if (!out->fatal && seq > seqChunks) out->fatal = YES;
            if (!out->fatal) {
                if (out->frameCount < APNG_MAX_FRAMES) {
                    out->frameNum[out->frameCount] = be16(data + 20);
                    out->frameDen[out->frameCount] = be16(data + 22);
                }
                out->frameCount++;
                seqNext = seq + 1;
            }
            seqChunks++;
        } else if (!memcmp(type, "fdAT", 4) && clen >= 4) {
            uint32_t seq = be32(data);
            if (!out->fatal && seq == seqNext) seqNext = seq + 1;
            seqChunks++;
        } else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + clen;
    }
    /* Host FrameInfo keeps a single entry once the sequence is fatal. */
    if (out->fatal && out->frameCount > 1) out->frameCount = 1;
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
    BOOL fatal = NO;
    uint32_t seqChunks = 0, seqNext = 0;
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
            uint32_t seq = be32(data);
            if (seq > seqChunks) fatal = YES;
            if (!fatal && nframes < 64) {
                apngframe *f = &frames[nframes];
                memset(f, 0, sizeof *f);
                f->w = be32(data + 4); f->h = be32(data + 8);
                f->x = be32(data + 12); f->y = be32(data + 16);
                f->dispose = data[24]; f->blend = data[25];
                if (!seenFcTL && !seenIDAT) frame0UsesIDAT = YES;
                nframes++;
                seqNext = seq + 1;
            }
            seqChunks++;
            seenFcTL = YES;
        } else if (!memcmp(type, "IDAT", 4)) {
            seenIDAT = YES;
            if (frame0UsesIDAT && nframes == 1) apng_zappend(&frames[0], data, clen);
        } else if (!memcmp(type, "fdAT", 4) && clen >= 4) {
            uint32_t seq = be32(data);
            if (!fatal && nframes > 0 && seq == seqNext) {
                apng_zappend(&frames[nframes - 1], data + 4, clen - 4);
                seqNext = seq + 1;
            }
            seqChunks++;
        } else if (!memcmp(type, "IEND", 4)) break;
        pos += 12 + clen;
    }
    if (fatal && index >= 1) goto done;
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
        unsigned char *raw = NULL;
        if (f->zlen > 0) {
            raw = malloc(need ? need : 1);
            if (!raw) goto done;
            uLongf rawLen = (uLongf)need;
            int zr = uncompress(raw, &rawLen, f->zdata, (uLong)f->zlen);
            if (zr != Z_OK) {
                /* Host yields a blank canvas for the failing frame and for
                   every later frame. */
                free(raw);
                memset(canvas, 0, (size_t)W * H * 4);
                break;
            }
        }
        if (!raw) {
            /* A frame with no data composites as a fully transparent source:
               SOURCE clears the rect, OVER leaves it. */
            if (f->blend != 1)
                for (uint32_t yy = 0; yy < f->h; yy++)
                    for (uint32_t xx = 0; xx < f->w; xx++) {
                        uint32_t cx = f->x + xx, cy = f->y + yy;
                        if (cx < W && cy < H) memset(canvas + ((size_t)cy * W + cx) * 4, 0, 4);
                    }
            prevDispose = f->dispose; prevX = f->x; prevY = f->y; prevW = f->w; prevH = f->h;
            continue;
        }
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
                        /* Host truncates the OVER result (apng2 frame 1: 9.96 -> 9,
                           14.94 -> 14), it does not round. */
                        double sa = rgba[3] / 255.0, da = dp[3] / 255.0;
                        double oa = sa + da * (1 - sa);
                        if (oa <= 0) { dp[0] = dp[1] = dp[2] = dp[3] = 0; }
                        else {
                            for (int k = 0; k < 3; k++) {
                                double oc = (rgba[k] * sa + dp[k] * da * (1 - sa)) / oa;
                                dp[k] = (unsigned char)(oc > 255 ? 255 : oc < 0 ? 0 : oc);
                            }
                            dp[3] = (unsigned char)(oa * 255);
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
            cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs) cs = CGColorSpaceCreateDeviceRGB();
            /* Host APNG frames are RGBA with alpha=Last even for an RGB
               IHDR (apng fixture): the animation canvas carries alpha. */
            bi = (CGBitmapInfo)kCGImageAlphaLast;
        } else {
            cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs) cs = CGColorSpaceCreateDeviceRGB();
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
    BOOL hasICC;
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
        } else if (marker == 0xE2 && segdata >= 12 && !memcmp(seg, "ICC_PROFILE\0", 12)) {
            out->hasICC = YES;
        } else if ((marker == 0xC0 || marker == 0xC1 || marker == 0xC2) && segdata >= 6) {
            out->hasSOF = YES;
            out->precision = seg[0]; out->height = be16(seg + 1); out->width = be16(seg + 3); out->components = seg[5];
        }
        i += 2 + seglen;
    }
}

/* Assemble the APP2 ICC_PROFILE segments (sequence-numbered) into one
   profile; an incomplete set is discarded like an unreadable profile. */
static CFDataRef jpeg_icc_profile(const unsigned char *p, CFIndex len)
{
    const unsigned char *seg[256] = {0};
    uint32_t segLen[256] = {0};
    int count = -1, seen = 0;
    if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) return NULL;
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned char m = p[i + 1];
        if (m == 0xFF) { i++; continue; }
        if (m == 0xDA || m == 0xD9) break;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }
        uint32_t sl = be16(p + i + 2);
        if (sl < 2 || i + 2 + (CFIndex)sl > len) break;
        if (m == 0xE2 && sl >= 16 && !memcmp(p + i + 4, "ICC_PROFILE\0", 12)) {
            const unsigned char *s = p + i + 4;
            int seq = s[12], n = s[13];
            if (n > 0 && seq >= 1 && seq <= n && (count < 0 || count == n)) {
                count = n;
                if (!seg[seq - 1]) { seg[seq - 1] = s + 14; segLen[seq - 1] = sl - 16; seen++; }
            }
        }
        i += 2 + sl;
    }
    if (count <= 0 || seen != count) return NULL;
    CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
    if (!d) return NULL;
    for (int k = 0; k < count; k++) CFDataAppendBytes(d, seg[k], segLen[k]);
    return d;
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
    int frameDisposal[GIF_MAX_FRAMES];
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
    BOOL pendTrans = NO, pendDelay = NO; int pendDelayCs = 0; int pendDisposal = 0;
    while (i < len) {
        unsigned char b = p[i];
        if (b == 0x3B) break;
        if (b == 0x21 && i + 1 < len) {
            unsigned char label = p[i + 1];
            i += 2;
            if (label == 0xF9) {
                if (i < len && p[i] == 4 && i + 5 <= len) {
                    pendTrans = (p[i + 1] & 1) ? YES : NO;
                    pendDisposal = (p[i + 1] >> 2) & 7;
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
                out->frameDisposal[f] = pendDisposal;
            }
            out->frameCount++;
            pendTrans = NO; pendDelay = NO; pendDisposal = 0;
            unsigned char ip = p[i + 9];
            i += 10;
            if (ip & 0x80) i += 3 * (1 << ((ip & 7) + 1));
            if (i < len) i++; /* LZW minimum code size */
            while (i < len && p[i]) i += 1 + p[i];
            i++;
        } else break;
    }
}

/* Count GIF frames whose image data is completely present in the buffer
   (incremental availability; host reports only complete frames). */
static int f96_gif_avail_frames(CFDataRef data)
{
    if (!data) return 0;
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    if (len < 13 || memcmp(p, "GIF8", 4)) return 0;
    CFIndex i = 13;
    if (p[10] & 0x80) {
        CFIndex gct = 3 * (1 << ((p[10] & 7) + 1));
        if (i + gct > len) return 0;
        i += gct;
    }
    int frames = 0;
    while (i < len) {
        unsigned char b = p[i];
        if (b == 0x3B) break;
        if (b == 0x21) { /* extension: label + sub-blocks */
            i += 2;
            BOOL done = NO;
            while (i < len && !done) {
                unsigned char sz = p[i++];
                if (sz == 0) done = YES;
                else { if (i + sz > len) return frames; i += sz; }
            }
            if (!done) return frames;
            continue;
        }
        if (b != 0x2C) return frames;
        if (i + 10 > len) return frames;
        unsigned char packed = p[i + 9];
        i += 10;
        if (packed & 0x80) {
            CFIndex lct = 3 * (1 << ((packed & 7) + 1));
            if (i + lct > len) return frames;
            i += lct;
        }
        if (i >= len) return frames;
        i++; /* LZW minimum code size */
        BOOL done = NO;
        while (i < len && !done) {
            unsigned char sz = p[i++];
            if (sz == 0) done = YES;
            else { if (i + sz > len) return frames; i += sz; }
        }
        if (!done) return frames;
        frames++;
    }
    return frames;
}
static BOOL f96_is_gif_type(CFStringRef t)
{
    return t && CFEqual(t, CFSTR("com.compuserve.gif"));
}

/* Partial PNG decode for truncated IDAT streams (host returns an image
   with the rows the compressed data covers, the rest zero-filled).
   8-bit non-interlaced colour types 0/2/4/6 only; NULL otherwise. */
static void f96_png_layout(const pnginfo *info, int channels, int *bpc, int *bpp, CGBitmapInfo *alpha, CGBitmapInfo *order)
{
    int sample = info->depth / 8;
    int components = channels;
    *alpha = kCGImageAlphaNone;
    if (info->ctype == 6 || info->ctype == 4) *alpha = kCGImageAlphaLast;
    else if (info->ctype == 2 && sample == 1) { *alpha = kCGImageAlphaNoneSkipLast; components = 4; }
    *bpc = info->depth;
    *bpp = components * info->depth;
    *order = sample == 2 ? kCGBitmapByteOrder16Host : kCGBitmapByteOrderDefault;
}

static const void *f96_no_png_bytes(void *info)
{
    (void)info;
    return NULL;
}

static CGImageRef f96_decode_png_partial(const unsigned char *p, CFIndex len, BOOL incremental)
{
    pnginfo info;
    parse_png(p, len, &info);
    if (!info.ok || (info.depth != 8 && info.depth != 16) || info.interlace != 0) return NULL;
    int channels = info.ctype == 0 ? 1 : info.ctype == 2 ? 3 : info.ctype == 4 ? 2 : info.ctype == 6 ? 4 : 0;
    if (!channels || info.width == 0 || info.height == 0) return NULL;
    int sample = info.depth / 8;
    CFMutableDataRef idat = CFDataCreateMutable(NULL, 0);
    BOOL sawIDAT = NO, idatIncomplete = NO;
    for (CFIndex pos = 8; pos + 8 <= len; ) {
        uint32_t clen = be32(p + pos);
        const unsigned char *type = p + pos + 4;
        CFIndex avail = len - (pos + 8);
        if (avail < 0) avail = 0;
        if (avail > (CFIndex)clen) avail = clen;
        if (!memcmp(type, "IDAT", 4)) {
            sawIDAT = YES;
            if (avail < (CFIndex)clen) idatIncomplete = YES;
            if (avail > 0) CFDataAppendBytes(idat, p + pos + 8, avail);
        }
        if (!memcmp(type, "IEND", 4)) break;
        if (pos + 12 + (CFIndex)clen > len) break;
        pos += 12 + clen;
    }
    /* Host returns an image once an IDAT header is present, even when
       the compressed data is empty, truncated or corrupt. */
    if (!sawIDAT) { CFRelease(idat); return NULL; }
    if (incremental && idatIncomplete) {
        /* Host keeps the image empty (no pixel data yet) until the IDAT
           payload is complete; the zero mask keeps the empty image from
           painting uninitialized spans.  Its provider has no bytes at
           all (CopyData returns NULL), not an empty data object. */
        CFRelease(idat);
        int bpc, bpp;
        CGBitmapInfo alpha, order;
        f96_png_layout(&info, channels, &bpc, &bpp, &alpha, &order);
        BOOL gray = info.ctype == 0 || info.ctype == 4;
        CGColorSpaceRef cs = gray ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateDeviceRGB();
        if (!cs) return NULL;
        static const O2DataProviderDirectCallbacks noBytes = { 0, f96_no_png_bytes, NULL, NULL, NULL };
        CGDataProviderRef dp = (CGDataProviderRef)O2DataProviderCreateDirect(NULL, 0, &noBytes);
        CGImageRef img = dp ? CGImageCreate(info.width, info.height, (size_t)bpc, (size_t)bpp,
            (size_t)info.width * (size_t)(bpp / 8), cs, alpha | order, dp, NULL, false, kCGRenderingIntentDefault) : NULL;
        if (dp) CGDataProviderRelease(dp);
        CGColorSpaceRelease(cs);
        CGImageRef mask = NULL;
        size_t mlen = (size_t)info.width * info.height;
        unsigned char *mzero = calloc(1, mlen ? mlen : 1);
        if (mzero) {
            CFDataRef md = CFDataCreate(NULL, mzero, (CFIndex)mlen);
            CGDataProviderRef mdp = md ? CGDataProviderCreateWithCFData(md) : NULL;
            if (mdp) mask = CGImageMaskCreate(info.width, info.height, 8, 8, info.width, mdp, NULL, false);
            if (mdp) CGDataProviderRelease(mdp);
            if (md) CFRelease(md);
            free(mzero);
        }
        CGImageRef out = (img && mask) ? CGImageCreateWithMask(img, mask) : NULL;
        if (mask) CGImageRelease(mask);
        if (img) CGImageRelease(img);
        return out;
    }
    size_t rowBytes = (size_t)info.width * channels * sample;
    size_t streamLen = 0;
    if (__builtin_mul_overflow((size_t)info.height, rowBytes + 1, &streamLen)) { CFRelease(idat); return NULL; }
    unsigned char *stream = calloc(1, streamLen);
    if (!stream) { CFRelease(idat); return NULL; }
    z_stream zs;
    memset(&zs, 0, sizeof zs);
    zs.next_in = (Bytef *)CFDataGetBytePtr(idat);
    zs.avail_in = (uInt)CFDataGetLength(idat);
    zs.next_out = stream;
    zs.avail_out = (uInt)streamLen;
    if (inflateInit(&zs) != Z_OK) { free(stream); CFRelease(idat); return NULL; }
    while (zs.avail_in > 0 && zs.avail_out > 0) {
        int zr = inflate(&zs, Z_NO_FLUSH);
        if (zr != Z_OK && zr != Z_STREAM_END && zr != Z_BUF_ERROR) break;
        if (zr == Z_BUF_ERROR || zr == Z_STREAM_END) break;
    }
    inflateEnd(&zs);
    CFRelease(idat);
    size_t produced = streamLen - zs.avail_out;
    size_t filterBpp = (size_t)channels * sample;
    unsigned char *rows = calloc(1, (size_t)info.height * rowBytes);
    if (!rows) { free(stream); return NULL; }
    for (uint32_t y = 0; y < info.height; y++) {
        size_t off = (size_t)y * (rowBytes + 1);
        if (off + 1 + rowBytes > produced) break;
        unsigned char filter = stream[off];
        unsigned char *dst = rows + (size_t)y * rowBytes;
        unsigned char *src = stream + off + 1;
        unsigned char *prev = y ? rows + (size_t)(y - 1) * rowBytes : NULL;
        for (size_t i = 0; i < rowBytes; i++) {
            int a = i >= filterBpp ? dst[i - filterBpp] : 0;
            int b = prev ? prev[i] : 0;
            int c = (prev && i >= filterBpp) ? prev[i - filterBpp] : 0;
            int pr = a + b - c, pa = abs(pr - a), pb = abs(pr - b), pc = abs(pr - c);
            int pred = (pa <= pb && pa <= pc) ? a : (pb <= pc) ? b : c;
            int v = src[i];
            switch (filter) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) >> 1; break;
                case 4: v += pred; break;
                default: break;
            }
            dst[i] = (unsigned char)v;
        }
    }
    free(stream);
    /* Expand to the layouts the normal decode path produces. */
    if (sample == 2 && (kCGBitmapByteOrder16Host & kCGBitmapByteOrderMask) == kCGBitmapByteOrder16Little) {
        for (size_t i = 0; i + 1 < (size_t)info.height * rowBytes; i += 2) {
            unsigned char t = rows[i]; rows[i] = rows[i + 1]; rows[i + 1] = t;
        }
    }
    unsigned char *pixels = rows;
    size_t pixRow = rowBytes;
    int bpc, bpp;
    CGBitmapInfo alpha, order;
    f96_png_layout(&info, channels, &bpc, &bpp, &alpha, &order);
    BOOL gray = info.ctype == 0 || info.ctype == 4;
    if (info.ctype == 2 && sample == 1) {
        /* Host partial decode of an RGB stream keeps the fourth byte as a
           real (opaque) alpha channel: alpha Last, not NoneSkipLast. */
        alpha = kCGImageAlphaLast;
        pixRow = (size_t)info.width * (channels + 1);
        pixels = calloc(1, (size_t)info.height * pixRow);
        if (!pixels) { free(rows); return NULL; }
        for (uint32_t y = 0; y < info.height; y++)
            for (uint32_t x = 0; x < info.width; x++) {
                unsigned char *d = pixels + (size_t)y * pixRow + (size_t)x * (channels + 1);
                unsigned char *s = rows + (size_t)y * rowBytes + (size_t)x * channels;
                memcpy(d, s, channels);
                d[channels] = 255;
            }
    }
    CGColorSpaceRef cs = png_icc_space(&info, gray);
    if (!cs) cs = gray ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = gray ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateDeviceRGB();
    CFDataRef bytes = CFDataCreate(NULL, pixels, (CFIndex)((size_t)info.height * pixRow));
    CGDataProviderRef dp = bytes ? CGDataProviderCreateWithCFData(bytes) : NULL;
    CGImageRef out = dp ? CGImageCreate(info.width, info.height, bpc, bpp, pixRow, cs, alpha | order, dp, NULL, false, kCGRenderingIntentDefault) : NULL;
    if (dp) CGDataProviderRelease(dp);
    if (bytes) CFRelease(bytes);
    if (cs) CGColorSpaceRelease(cs);
    if (pixels != rows) free(pixels);
    free(rows);
    return out;
}

static BOOL f96_jpeg_has_sos(CFDataRef data)
{
    if (!data) return NO;
    const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) return NO;
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) return NO;
        unsigned char m = p[i + 1];
        if (m == 0xDA) return YES;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD9)) { i += 2; continue; }
        uint32_t sl = ((uint32_t)p[i + 2] << 8) | p[i + 3];
        if (sl < 2 || i + 2 + (CFIndex)sl > len) return NO;
        i += 2 + sl;
    }
    return NO;
}

static CFStringRef sniff_type(const unsigned char *p, CFIndex len);
static BOOL f84_type_allowed(CFStringRef type);

/* Host: a source whose sniffed type is blocked by SetAllowableTypes
   reports no type and a count of zero, whatever the decoder sees. */
static BOOL f96_type_blocked(CFDataRef data)
{
    if (!data || CFDataGetLength(data) == 0) return NO;
    CFStringRef raw = sniff_type(CFDataGetBytePtr(data), CFDataGetLength(data));
    return raw && !f84_type_allowed(raw);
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
    BOOL _jpegWedge;
    BOOL _firstChunkSeen;
}
- (CGImageRef)createImageAtIndex:(unsigned)index options:(CFDictionaryRef)options normalize:(BOOL)normalize;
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
   factor != 0: Catmull-Rom resample (host PNG subsample);
   factor == 0: box average (JPEG/TIFF subsample). */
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
    if (factor) {
        /* Host (probed): cubic Catmull-Rom, clamp-to-edge, output centre at
           (i + 0.5) * src / dst - 0.5. */
        int *xi = calloc(tw * 4, sizeof(int));
        int *yi = calloc(th * 4, sizeof(int));
        double *xw = calloc(tw * 4, sizeof(double));
        double *yw = calloc(th * 4, sizeof(double));
        if (!xi || !yi || !xw || !yw) {
            free(xi); free(yi); free(xw); free(yw);
            free(srcbuf); free(boxed); CGColorSpaceRelease(rgb); return NULL;
        }
        for (size_t dx = 0; dx < tw; dx++) {
            double c = ((double)dx + 0.5) * (double)sw / (double)tw - 0.5;
            double fl = floor(c);
            for (int k = 0; k < 4; k++) {
                long ix = (long)fl - 1 + k;
                double t = c - (double)ix;
                if (t < 0) t = -t;
                double wgt = 0;
                if (t < 1.0) wgt = (1.5 * t - 2.5) * t * t + 1.0;
                else if (t < 2.0) wgt = ((-0.5 * t + 2.5) * t - 4.0) * t + 2.0;
                if (ix < 0) ix = 0;
                if (ix > (long)sw - 1) ix = (long)sw - 1;
                xi[dx * 4 + k] = (int)ix;
                xw[dx * 4 + k] = wgt;
            }
        }
        for (size_t dy = 0; dy < th; dy++) {
            double c = ((double)dy + 0.5) * (double)sh / (double)th - 0.5;
            double fl = floor(c);
            for (int k = 0; k < 4; k++) {
                long iy = (long)fl - 1 + k;
                double t = c - (double)iy;
                if (t < 0) t = -t;
                double wgt = 0;
                if (t < 1.0) wgt = (1.5 * t - 2.5) * t * t + 1.0;
                else if (t < 2.0) wgt = ((-0.5 * t + 2.5) * t - 4.0) * t + 2.0;
                if (iy < 0) iy = 0;
                if (iy > (long)sh - 1) iy = (long)sh - 1;
                yi[dy * 4 + k] = (int)iy;
                yw[dy * 4 + k] = wgt;
            }
        }
        for (size_t dy = 0; dy < th; dy++)
            for (size_t dx = 0; dx < tw; dx++) {
                double acc[4] = {0, 0, 0, 0};
                for (int ky = 0; ky < 4; ky++) {
                    const unsigned char *row = srcbuf + (size_t)yi[dy * 4 + ky] * sw * 4;
                    double wy = yw[dy * 4 + ky];
                    for (int kx = 0; kx < 4; kx++) {
                        const unsigned char *px = row + (size_t)xi[dx * 4 + kx] * 4;
                        double wv = wy * xw[dx * 4 + kx];
                        for (int c = 0; c < 4; c++) acc[c] += wv * (double)px[c];
                    }
                }
                unsigned char *op = boxed + (dy * tw + dx) * 4;
                for (int c = 0; c < 4; c++) {
                    double v = acc[c] + 0.5;
                    if (v < 0) v = 0;
                    if (v > 255) v = 255;
                    op[c] = (unsigned char)v;
                }
            }
        free(xi); free(yi); free(xw); free(yw);
    } else {
        for (size_t dy = 0; dy < th; dy++) {
            size_t y0 = dy * sh / th;
            size_t y1 = (dy + 1) * sh / th;
            if (y1 <= y0) y1 = y0 + 1;
            if (y1 > sh) y1 = sh;
            for (size_t dx = 0; dx < tw; dx++) {
                size_t x0 = dx * sw / tw;
                size_t x1 = (dx + 1) * sw / tw;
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

/* Host: a non-final incremental PNG/JPEG source hands out opaque RGB data
   labelled Last (alpha=3) instead of NoneSkipLast; pixel bytes are
   unchanged for opaque alpha. */
static CGImageRef f84_alpha_last(CGImageRef img)
{
    if (!img || CGImageGetAlphaInfo(img) != kCGImageAlphaNoneSkipLast) return img;
    CGDataProviderRef dp = CGImageGetDataProvider(img);
    if (!dp) return img;
    CGBitmapInfo bi = (CGBitmapInfo)(kCGImageAlphaLast |
                                    (CGImageGetBitmapInfo(img) & kCGBitmapByteOrderMask));
    CGImageRef out = CGImageCreate(CGImageGetWidth(img), CGImageGetHeight(img),
                                  CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                  CGImageGetBytesPerRow(img), CGImageGetColorSpace(img), bi, dp,
                                  NULL, false, CGImageGetRenderingIntent(img));
    if (!out) return img;
    CGImageRelease(img);
    return out;
}

@implementation _F29ImageSource

- (CFTypeID)_cfTypeID
{
    return CGImageSourceGetTypeID();
}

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
static BOOL g_allowableTypesSet = NO;
static BOOL f84_type_allowed(CFStringRef type)
{
    if (!g_allowableTypesSet || !g_allowableTypes) return YES;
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
    else if (_eden_icns_sniff(p, len)) t = CFSTR("com.apple.icns");
    else if (_iio_is_webp(p, (size_t)len)) t = CFSTR("org.webmproject.webp");
    else if (_iio_is_avif(p, (size_t)len)) t = CFSTR("public.avif");
    else if (_iio_is_exr(p, (size_t)len)) t = CFSTR("com.ilm.openexr-image");
    return t;
}

- (void)setData:(CFDataRef)data increment:(int)mode
{
    /* mode: 0 = replace (WithData), 1 = append (incremental) */
    if (mode == 1 && _final) return; /* host ignores updates after final */
    if (mode == 0) {
        _jpegWedge = NO; _firstChunkSeen = NO;
        if (_data) CFRelease(_data);
        _data = CFDataCreateMutable(NULL, 0);
        if (data) CFDataAppendBytes(_data, CFDataGetBytePtr(data), CFDataGetLength(data));
    } else {
        /* Incremental updates carry the entire data so far, not a delta. */
        if (!_data) _data = CFDataCreateMutable(NULL, 0);
        CFDataSetLength(_data, 0);
        if (data) CFDataAppendBytes(_data, CFDataGetBytePtr(data), CFDataGetLength(data));
        _updates++;
        if (!_firstChunkSeen && data && CFDataGetLength(data) > 0) {
            _firstChunkSeen = YES;
            const unsigned char *p = (const unsigned char *)CFDataGetBytePtr(data);
            CFIndex n = CFDataGetLength(data);
            if (n >= 8 && n <= 20 && p[0] == 0xFF && p[1] == 0xD8) _jpegWedge = YES; /* host: first chunk covering only part of the 20-byte JPEG header wedges the plugin */
        }
    }
    _dirty = YES;
    _decodedTried = NO;
    if (_sigType) { CFRelease(_sigType); _sigType = NULL; }
    if (_data && CFDataGetLength(_data) > 0) {
        CFStringRef t = sniff_type(CFDataGetBytePtr(_data), CFDataGetLength(_data));
        if (t && !f84_type_allowed(t)) t = NULL;
        if (t) _sigType = CFRetain(t);
    }
}

- (void)rebuild
{
    if (!_dirty) return;
    _dirty = NO;
    [_src release]; _src = nil;
    if (!_data || CFDataGetLength(_data) == 0) return;
    if (_sigType && (CFEqual(_sigType, CFSTR("com.apple.icns")) ||
                     CFEqual(_sigType, CFSTR("org.webmproject.webp")) ||
                     CFEqual(_sigType, CFSTR("public.avif")) ||
                     CFEqual(_sigType, CFSTR("com.ilm.openexr-image")))) return;
    if (_sigType && CFEqual(_sigType, CFSTR("public.tiff")) &&
        _iio_tiff_uses_webp(CFDataGetBytePtr(_data), (size_t)CFDataGetLength(_data))) return;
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
    if (_jpegWedge) return 0;
    if (f96_type_blocked(_data)) return 0;
    if (_sigType && _data) {
        const uint8_t *bp = CFDataGetBytePtr(_data);
        size_t blen = (size_t)CFDataGetLength(_data);
        if (CFEqual(_sigType, CFSTR("com.apple.icns"))) return _eden_icns_count(bp, (CFIndex)blen);
        if (CFEqual(_sigType, CFSTR("org.webmproject.webp"))) return (unsigned)_iio_webp_count(bp, blen);
        if (CFEqual(_sigType, CFSTR("public.avif"))) return (unsigned)_iio_avif_count(bp, blen);
        if (CFEqual(_sigType, CFSTR("com.ilm.openexr-image"))) return (unsigned)_iio_exr_count(bp, blen);
        if (CFEqual(_sigType, CFSTR("public.tiff")) && _iio_tiff_uses_webp(bp, blen))
            return (unsigned)_iio_tiff_count(bp, blen);
    }
    if (_incremental && !_final && f96_is_gif_type(_sigType)) return (unsigned)f96_gif_avail_frames(_data);
    if (_incremental && !_sigType) return 0;
    if (_data) {
        apnginfo ai;
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        if (ai.ok) return ai.fatal ? 1 : ai.numFrames;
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
    if (f96_type_blocked(_data)) return nil;
    return _src ? [_src type] : _sigType;
}

- (BOOL)canDecodeAtIndex:(unsigned)index
{
    if (_jpegWedge) return NO;
    if (_sigType && _data) {
        const uint8_t *bp = CFDataGetBytePtr(_data);
        size_t blen = (size_t)CFDataGetLength(_data);
        if (CFEqual(_sigType, CFSTR("com.apple.icns"))) return index < _eden_icns_count(bp, (CFIndex)blen);
        if (CFEqual(_sigType, CFSTR("org.webmproject.webp"))) return index < _iio_webp_count(bp, blen);
        if (CFEqual(_sigType, CFSTR("public.avif"))) return index < _iio_avif_count(bp, blen);
        if (CFEqual(_sigType, CFSTR("com.ilm.openexr-image"))) return index < _iio_exr_count(bp, blen);
        if (CFEqual(_sigType, CFSTR("public.tiff")) && _iio_tiff_uses_webp(bp, blen))
            return index < _iio_tiff_count(bp, blen);
    }
    if (_incremental && !_final && f96_is_gif_type(_sigType) && index >= (unsigned)f96_gif_avail_frames(_data)) return NO;
    if (_decodedTried && _decodedIndex == index) return _decodedOK;
    _decodedTried = YES; _decodedIndex = index; _decodedOK = NO;
    apnginfo ai;
    ai.ok = NO;
    BOOL isPng = NO;
    if (_data && _sigType && [(NSString *)_sigType isEqualToString:@"public.png"]) {
        isPng = YES;
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        /* Host keeps an APNG frame incomplete until the next frame's
           fcTL (or IEND) proves its data ended, even when zlib already
           yields a full frame. */
        if (ai.ok && !apng_frame_closed(CFDataGetBytePtr(_data), CFDataGetLength(_data), index))
            return NO;
    }
    if (_src && index < [_src count]) {
        CGImageRef img = [_src createImageAtIndex:index options:NULL];
        if (img) { _decodedOK = YES; CGImageRelease(img); }
    }
    if (!_decodedOK && isPng && ai.ok) {
        /* APNG frames decode outside O2ImageSource, so the cached
           decodability check must try the same path the public decode uses. */
        CGImageRef img = apng_decode_image(CFDataGetBytePtr(_data), CFDataGetLength(_data), index);
        if (img) { _decodedOK = YES; CGImageRelease(img); }
    }
    if (!_decodedOK && isPng && !ai.ok && index == 0 && _data) {
        /* Truncated PNG: the public decode falls back to the partial
           decoder, so the status must agree with it. */
        CGImageRef img = f96_decode_png_partial(CFDataGetBytePtr(_data), CFDataGetLength(_data), _incremental && !_final);
        if (img) { _decodedOK = YES; CGImageRelease(img); }
    }
    return _decodedOK;
}

- (int)statusAtIndex:(unsigned)index
{
    [self rebuild];
    if (!_incremental) return [self status];
    if (_final && _sigType) return kCGImageStatusComplete;
    if (!_final && f96_is_gif_type(_sigType)) {
        /* Host: a complete GIF frame reports Incomplete until a later
           frame is also complete; indexes past the available frames
           report InvalidData (while any frame is available). */
        int avail = f96_gif_avail_frames(_data);
        if ((int)index < avail) return ((int)index + 1 < avail) ? kCGImageStatusComplete : kCGImageStatusIncomplete;
        return avail > 0 ? kCGImageStatusInvalidData : kCGImageStatusIncomplete;
    }
    if ([self canDecodeAtIndex:index]) return kCGImageStatusComplete;
    CFIndex dlen = _data ? CFDataGetLength(_data) : 0;
    if (!_sigType) {
        if (dlen == 0 && _updates == 0) return kCGImageStatusUnexpectedEOF;
        if (dlen < 5) return kCGImageStatusReadingHeader;
        return kCGImageStatusUnknownType;
    }
    if (dlen < 8) return kCGImageStatusReadingHeader;
    {
        unsigned cnt = [self count];
        if (cnt > 0 && index >= cnt) return kCGImageStatusInvalidData;
    }
    return kCGImageStatusIncomplete;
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
    if (_sigType && _data) {
        const uint8_t *bp = CFDataGetBytePtr(_data);
        size_t blen = (size_t)CFDataGetLength(_data);
        if (CFEqual(_sigType, CFSTR("com.apple.icns"))) return _eden_icns_copy_properties(bp, (CFIndex)blen, index);
        if (CFEqual(_sigType, CFSTR("org.webmproject.webp"))) return _iio_webp_copy_properties(bp, blen, index, NO);
        if (CFEqual(_sigType, CFSTR("public.avif"))) return _iio_avif_copy_properties(bp, blen, index, NO);
        if (CFEqual(_sigType, CFSTR("com.ilm.openexr-image"))) return _iio_exr_copy_properties(bp, blen, index, NO);
        if (CFEqual(_sigType, CFSTR("public.tiff")) && _iio_tiff_uses_webp(bp, blen))
            return _iio_tiff_copy_properties(bp, blen, index, NO);
    }
    apnginfo ai; BOOL isApng = NO;
    if (_data) {
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        isApng = ai.ok;
    }
    if (_jpegWedge) return nil;
    if (!_src && !isApng) {
        return nil;
    }
    if (_incremental && !_final) {
        if (index >= [self count]) return nil;
        /* Host returns a dictionary from the first header bytes on, but
           fills per-image pixel properties only once the frame decodes. */
        if (![self canDecodeAtIndex:(unsigned)index])
            return CFDictionaryCreate(NULL, NULL, NULL, 0,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    if (isApng && index >= (ai.fatal ? 1 : ai.numFrames)) return nil;
    if (!isApng && index >= [self count]) return nil;
    /* Host APNG frames after the first still carry the base PNG properties
       (Gamma, sRGBIntent, Chromaticities): the underlying source has only
       the first frame and the PNG-derived properties are added by
       augmentProperties for index 0, so base them on this source's own
       index 0 properties. */
    CFDictionaryRef base = NULL;
    if (_src) {
        if (isApng && index >= [_src count] && [_src count] > 0)
            base = [self copyPropertiesAtIndex:0 options:options];
        else if (index < [_src count])
            base = [_src copyPropertiesAtIndex:index options:options];
    }
    CFDictionaryRef aug = [self augmentProperties:base index:index fileLevel:NO];
    /* Host: while an incremental source is not final, an RGB stream decodes
       with an opaque fourth alpha byte and the properties say HasAlpha;
       the final decode drops it again. */
    if (!isApng && aug && _incremental && !_final && _data && _sigType &&
        CFDictionaryGetCount(aug) > 0) {
        BOOL addHA = NO;
        if (CFEqual(_sigType, CFSTR("public.png"))) {
            pnginfo pi; parse_png(CFDataGetBytePtr(_data), CFDataGetLength(_data), &pi);
            if (pi.ok && pi.ctype == 2 && pi.depth == 8 && pi.interlace == 0) addHA = YES;
        } else if (CFEqual(_sigType, CFSTR("public.jpeg"))) {
            addHA = YES;
        }
        if (addHA) {
            NSMutableDictionary *m = [(NSDictionary *)aug mutableCopy];
            [m setObject:[NSNumber numberWithBool:YES] forKey:@"HasAlpha"];
            CFRelease(aug);
            aug = (CFDictionaryRef)[m copy];
            [m release];
        }
    }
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
    return [self createImageAtIndex:index options:options normalize:YES];
}

/* GIF frames are rectangles over the logical screen: composite frames
   0..index with each frame's disposal, transparent pixels keeping the
   canvas. Returns the canvas with AlphaLast when anything stays
   transparent, NoneSkipLast otherwise (host-observed formats). */
- (CGImageRef)createGifCanvasAtIndex:(unsigned)index
{
    gifinfo info;
    parse_gif(CFDataGetBytePtr(_data), CFDataGetLength(_data), &info);
    if (!info.ok || !info.width || !info.height) return NULL;
    size_t W = info.width, H = info.height;
    unsigned char *canvas = calloc(W * H * 4, 1);
    unsigned char *snap = calloc(W * H * 4, 1);
    if (!canvas || !snap) { free(canvas); free(snap); return NULL; }
    unsigned frames = [_src count];
    BOOL frameHadTrans = NO;
    for (unsigned f = 0; f <= index && f < frames; f++) {
        CGImageRef fr = [_src createImageAtIndex:f options:NULL];
        if (!fr) break;
        size_t fw = CGImageGetWidth(fr), fh = CGImageGetHeight(fr);
        CGDataProviderRef prov = CGImageGetDataProvider(fr);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        int fx = 0, fy = 0;
        int disp = 0;
        if ((int)f < info.frameCount) {
            fx = (int)info.frameX[f]; fy = (int)info.frameY[f];
            disp = info.frameDisposal[f];
            if (info.frameTrans[f]) frameHadTrans = YES;
        }
        if (disp == 3) memcpy(snap, canvas, W * H * 4);
        if (raw && CFDataGetLength(raw) >= (CFIndex)(fw * fh * 4)) {
            const unsigned char *px = CFDataGetBytePtr(raw);
            for (size_t y = 0; y < fh; y++) {
                for (size_t x = 0; x < fw; x++) {
                    int cx = fx + (int)x, cy = fy + (int)y;
                    if (cx < 0 || cy < 0 || cx >= (int)W || cy >= (int)H) continue;
                    const unsigned char *s = px + (y * fw + x) * 4;
                    if (!s[3]) continue;
                    unsigned char *d = canvas + ((size_t)cy * W + cx) * 4;
                    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255;
                }
            }
        }
        if (raw) CFRelease(raw);
        CGImageRelease(fr);
        /* Disposal applies before the next frame, never to the frame the
           caller asked for (host keeps the last frame's pixels). */
        if (f < index) {
            if (disp == 2) {
                for (size_t y = 0; y < fh; y++) {
                    for (size_t x = 0; x < fw; x++) {
                        int cx = fx + (int)x, cy = fy + (int)y;
                        if (cx < 0 || cy < 0 || cx >= (int)W || cy >= (int)H) continue;
                        memset(canvas + ((size_t)cy * W + cx) * 4, 0, 4);
                    }
                }
            } else if (disp == 3) {
                memcpy(canvas, snap, W * H * 4);
            }
        }
    }
    BOOL anyTrans = frameHadTrans;
    if (!anyTrans)
        for (size_t i = 0; i < W * H; i++)
            if (canvas[i * 4 + 3] != 255) { anyTrans = YES; break; }
    CFDataRef out = CFDataCreate(NULL, canvas, W * H * 4);
    free(canvas); free(snap);
    if (!out) return NULL;
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(out);
    CFRelease(out);
    if (!dp) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGImageRef result = CGImageCreate(W, H, 8, 32, W * 4, cs,
        (CGBitmapInfo)(anyTrans ? kCGImageAlphaLast : kCGImageAlphaNoneSkipLast),
        dp, NULL, false, kCGRenderingIntentDefault);
    CGColorSpaceRelease(cs);
    CGDataProviderRelease(dp);
    return result;
}

- (CGImageRef)createImageAtIndex:(unsigned)index options:(CFDictionaryRef)options normalize:(BOOL)normalize
{
    if (_jpegWedge) return nil;
    if (_sigType && _data) {
        const uint8_t *bp = CFDataGetBytePtr(_data);
        size_t blen = (size_t)CFDataGetLength(_data);
        if (CFEqual(_sigType, CFSTR("com.apple.icns"))) return _eden_icns_create_image(bp, (CFIndex)blen, index);
        if (CFEqual(_sigType, CFSTR("org.webmproject.webp"))) return _iio_webp_create_image(bp, blen, index);
        if (CFEqual(_sigType, CFSTR("public.avif"))) return _iio_avif_create_image(bp, blen, index);
        if (CFEqual(_sigType, CFSTR("com.ilm.openexr-image"))) return _iio_exr_create_image(bp, blen, index);
        if (CFEqual(_sigType, CFSTR("public.tiff")) && _iio_tiff_uses_webp(bp, blen))
            return _iio_tiff_create_image(bp, blen, index);
    }
    if (_incremental && !_final && f96_is_gif_type(_sigType) && index >= (unsigned)f96_gif_avail_frames(_data)) return nil;
    /* Truncated streams the host reports as undecodable: never hand
       them to the decoder (a JPEG with no SOS has no decodable frame). */
    if (_sigType && [(NSString *)_sigType isEqualToString:@"public.jpeg"] && _data && !f96_jpeg_has_sos(_data)) return nil;
    if (f96_is_gif_type(_sigType) && _data && f96_gif_avail_frames(_data) == 0) return nil;
    [self rebuild];
    if (f96_is_gif_type(_sigType) && _src && _data && index < [_src count]) {
        CGImageRef canvas = [self createGifCanvasAtIndex:index];
        if (canvas) return canvas;
    }
    CGImageRef img = nil;
    BOOL isApng = NO;
    apnginfo ai;
    if (_data) {
        parse_apng(CFDataGetBytePtr(_data), CFDataGetLength(_data), &ai);
        isApng = ai.ok;
    }
    if (isApng) {
        img = apng_decode_image(CFDataGetBytePtr(_data), CFDataGetLength(_data), index);
        if (img) return img;
        /* A sequence-number error leaves the host with only frame 0 (and no
           static image at all when fcTL0 itself was rejected). */
        if (ai.fatal) return nil;
    }
    if (_src && index < [_src count]) {
        /* pass options through except subsample (handled below) */
        img = [_src createImageAtIndex:index options:options];
    }
    BOOL partial = NO;
    if (!img && index == 0 && _data && _sigType && [(NSString *)_sigType isEqualToString:@"public.png"]) {
        img = f96_decode_png_partial(CFDataGetBytePtr(_data), CFDataGetLength(_data), _incremental && !_final);
        partial = (img != NULL);
    }
    if (!img && _data && _sigType && [(NSString *)_sigType isEqualToString:@"public.tiff"]) {
        img = decode_tiff_page(CFDataGetBytePtr(_data), (uint32_t)CFDataGetLength(_data), index);
        if (img && normalize) {
            /* host TIFF decode: RGBA NoneSkipLast via normalize path below */
            img = [self normalizeImage:img index:index];
        }
    }
    if (!img) return nil;
    if (!isApng && normalize) img = [self normalizeImage:img index:index];
    if (_incremental && !_final && !partial && _sigType &&
        (CFEqual(_sigType, CFSTR("public.png")) || CFEqual(_sigType, CFSTR("public.jpeg"))))
        img = f84_alpha_last(img);
    /* kCGImageSourceSubsampleFactor: the host rounds the factor down to the
       next power of two, then JPEG accepts 2/4/8, PNG 2/4 and TIFF only 2. */
    if (options) {
        CFNumberRef fn = (CFNumberRef)CFDictionaryGetValue(options, CFSTR("kCGImageSourceSubsampleFactor"));
        if (fn && CFGetTypeID(fn) == CFNumberGetTypeID()) {
            int factor = 0;
            CFNumberGetValue(fn, kCFNumberIntType, &factor);
            int eff = 1;
            while (eff * 2 <= factor) eff *= 2;
            CFStringRef type = _src ? [_src type] : _sigType;
            if (!type) type = _sigType;
            BOOL allowed = NO;
            if (type && [(NSString *)type isEqualToString:@"public.jpeg"]) allowed = (eff == 2 || eff == 4 || eff == 8);
            else if (type && [(NSString *)type isEqualToString:@"public.png"]) allowed = (eff == 2 || eff == 4);
            else if (type && [(NSString *)type isEqualToString:@"public.tiff"]) allowed = (eff == 2);
            if (allowed && eff > 1) {
                size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
                size_t tw = w / (size_t)eff, th = h / (size_t)eff;
                if (!tw) tw = 1;
                if (!th) th = 1;
                BOOL isPng = type && [(NSString *)type isEqualToString:@"public.png"];
                CGImageRef scaled = f84_scale_image(img, tw, th, isPng ? (size_t)eff : 0);
                if (scaled) { CGImageRelease(img); img = scaled; }
            }
        }
    }
    return img;
}

/* ICC profile 'desc' text: mluc (UTF-16BE), textDescription (ASCII count at
   offset 8, string at 12) or text. */
static NSString *icc_profile_name(const unsigned char *prof, size_t plen)
{
    if (prof == NULL || plen < 132) return nil;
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
            if (nrec >= 1 && recsz >= 12 && off + 16 + 12 <= plen) {
                const unsigned char *r = t + 16;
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
        } else if (!memcmp(t, "desc", 4) && sz >= 12) {
            uint32_t count = be32(t + 8);
            if (count > 0 && 12 + count <= sz)
                result = [[NSString alloc] initWithBytes:t + 12 length:count encoding:NSASCIIStringEncoding];
        } else if (!memcmp(t, "text", 4) && sz >= 8) {
            result = [[NSString alloc] initWithBytes:t + 8 length:sz - 8 encoding:NSASCIIStringEncoding];
        }
        break;
    }
    return [result autorelease];
}

/* ICC profile 'desc' text from an iCCP chunk payload (name\0, comp, zlib). */
static NSString *iccp_profile_name(const unsigned char *data, uint32_t len)
{
    size_t plen = 0;
    unsigned char *prof = iccp_profile_data(data, len, &plen);
    if (!prof) return nil;
    NSString *result = icc_profile_name(prof, plen);
    free(prof);
    return result;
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
            [gd setObject:[NSNumber numberWithDouble:ti->lat[0] + ti->lat[1] / 60.0 + ti->lat[2] / 3600.0]
                   forKey:@"Latitude"];
        }
        if (ti->hasLonRef) [gd setObject:[NSString stringWithUTF8String:ti->lonRef] forKey:@"LongitudeRef"];
        if (ti->hasLon) {
            [gd setObject:[NSNumber numberWithDouble:ti->lon[0] + ti->lon[1] / 60.0 + ti->lon[2] / 3600.0]
                   forKey:@"Longitude"];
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
    CFStringRef type = _src ? [_src type] : _sigType;
    if (!type) type = _sigType;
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
            if (info.hasICCP) {
                /* The host names the space from the ICC desc tag, not from
                   the iCCP chunk name the decoder reports; an unreadable
                   profile has no name at all. */
                NSString *pn = iccp_profile_name(info.iccp, info.iccpLen);
                if (pn) [m setObject:pn forKey:@"ProfileName"];
                else [m removeObjectForKey:@"ProfileName"];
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
        {
            CFMutableDictionaryRef iptc = _iio_extract_jpeg_iptc_dict(bytes, (size_t)len);
            if (iptc) {
                [m setObject:(NSDictionary *)iptc forKey:@"{IPTC}"];
                CFRelease(iptc);
            }
            const uint8_t *exifTiff = NULL;
            size_t exifLen = 0;
            if (_iio_extract_jpeg_exif(bytes, (size_t)len, &exifTiff, &exifLen)) {
                _iio_merge_exif_into_properties(exifTiff, exifLen, (CFMutableDictionaryRef)m);
            }
        }
        if (info.hasSOF) {
            if (![m objectForKey:@"PixelWidth"]) [m setObject:[NSNumber numberWithUnsignedInt:info.width] forKey:@"PixelWidth"];
            if (![m objectForKey:@"PixelHeight"]) [m setObject:[NSNumber numberWithUnsignedInt:info.height] forKey:@"PixelHeight"];
            if (![m objectForKey:@"Depth"]) [m setObject:[NSNumber numberWithInt:info.precision] forKey:@"Depth"];
            if (![m objectForKey:@"ColorModel"]) {
                const char *cm = info.components == 1 ? "Gray" : info.components == 3 ? "RGB" : info.components == 4 ? "CMYK" : NULL;
                if (cm) [m setObject:[NSString stringWithUTF8String:cm] forKey:@"ColorModel"];
            }
            if (info.hasICC) {
                CFDataRef icc = jpeg_icc_profile(bytes, len);
                if (icc && ![m objectForKey:@"ProfileName"]) {
                    NSString *pn = icc_profile_name(CFDataGetBytePtr(icc), (size_t)CFDataGetLength(icc));
                    if (pn) [m setObject:pn forKey:@"ProfileName"];
                }
                if (icc) CFRelease(icc);
            }
            if (info.components == 3 && ![m objectForKey:@"ProfileName"])
                [m setObject:@"sRGB IEC61966-2.1" forKey:@"ProfileName"];
            /* Host: a one-component scan without a profile is named after
               the gray space the decoder uses. */
            if (info.components == 1 && ![m objectForKey:@"ProfileName"])
                [m setObject:@"Generic Gray Gamma 2.2 Profile" forKey:@"ProfileName"];
        }
        if (info.hasExif) {
            apply_tiff_info(&info.exif, m);
            /* O2EXIFDecoder reports raw EXIF GPS tag names next to the
               normalized keys the host exposes; keep only the normalized. */
            NSMutableDictionary *gd = [[(NSDictionary *)[m objectForKey:@"{GPS}"] mutableCopy] autorelease];
            if (gd) {
                NSArray *keys = [[gd allKeys] copy];
                for (NSString *k in keys)
                    if ([k hasPrefix:@"GPS"] && [gd objectForKey:[k substringFromIndex:3]])
                        [gd removeObjectForKey:k];
                [keys release];
                [m setObject:gd forKey:@"{GPS}"];
            }
        }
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
        if (ti.hasICC && ![m objectForKey:@"ProfileName"]) {
            NSString *pn = icc_profile_name(ti.icc, ti.iccLen);
            if (pn) [m setObject:pn forKey:@"ProfileName"];
        }
        if (ti.hasXRes && ti.hasResUnit) {
            double mul = ti.resUnit == 3 ? 2.54 : 1.0;
            [m setObject:[NSNumber numberWithLongLong:lround(ti.xres * mul)] forKey:@"DPIWidth"];
            [m setObject:[NSNumber numberWithLongLong:lround(ti.yres * mul)] forKey:@"DPIHeight"];
        }
        if (!ti.hasXRes) [m removeObjectForKey:@"DPIWidth"];
        if (!ti.hasYRes) [m removeObjectForKey:@"DPIHeight"];
        /* Host: a page with an alpha sample reports HasAlpha. */
        if (![m objectForKey:@"HasAlpha"] &&
            ((ti.hasSPP && ti.spp >= 4) || (ti.hasExtra && ti.extra > 0)))
            [m setObject:[NSNumber numberWithBool:YES] forKey:@"HasAlpha"];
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
            if (bitcount <= 8) {
                /* Host: palette images keep the palette and report sRGB. */
                [m setObject:[NSNumber numberWithBool:YES] forKey:@"IsIndexed"];
                [m setObject:@"sRGB IEC61966-2.1" forKey:@"ProfileName"];
            }
            if (xppm) [m setObject:[NSNumber numberWithLongLong:lround(xppm * 0.0254)] forKey:@"DPIWidth"];
            if (yppm) [m setObject:[NSNumber numberWithLongLong:lround(yppm * 0.0254)] forKey:@"DPIHeight"];
        }
    }
done:
    {
        /* The host never reports an empty sub-dictionary (Onyx2D's EXIF
           reader creates one for an IFD entry without a value). */
        static const char *subKeys[] = { "{TIFF}", "{Exif}", "{GPS}", "{PNG}", "{JFIF}",
            "{GIF}", "{IPTC}", "{ExifAux}", "{8BIM}", NULL };
        for (int s = 0; subKeys[s]; s++) {
            NSString *k = [NSString stringWithUTF8String:subKeys[s]];
            NSDictionary *v = [m objectForKey:k];
            if (v && [v isKindOfClass:[NSDictionary class]] && [v count] == 0)
                [m removeObjectForKey:k];
        }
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

static BOOL hostIsBigEndian(void)
{
    union { uint16_t u; unsigned char b[2]; } v;
    v.u = 1;
    return v.b[0] == 0;
}

/* Host TIFF decode keeps the page's sample depth, photometric and declared
   alpha; the Onyx2D decoder collapses every page to 8-bit RGBA. Rebuild the
   host raster from the strips for plain uncompressed chunky pages. */
static CGImageRef tiff_native_image(const unsigned char *p, uint32_t len, const tiffinfo *ti)
{
    if (!ti->hasWidth || !ti->hasHeight || ti->width == 0 || ti->height == 0) return NULL;
    if (!ti->hasBits || (ti->bits != 8 && ti->bits != 16)) return NULL;
    if (ti->hasCompression && ti->compression != 1) return NULL;
    if (ti->hasPlanar && ti->planar == 2) return NULL;
    if (ti->hasOrientation && ti->orientation != 1) return NULL;
    if (!ti->hasPhotometric || (ti->photometric != 1 && ti->photometric != 2)) return NULL;
    int spp = ti->hasSPP ? ti->spp : (ti->photometric == 1 ? 1 : 3);
    if (spp != 1 && spp != 3 && spp != 4) return NULL;
    if (ti->photometric == 1 && spp == 3) return NULL;
    if (ti->photometric == 2 && spp < 3) return NULL;
    if (!ti->nStrips) return NULL;
    size_t W = ti->width, H = ti->height, bps = ti->bits / 8;
    size_t rowBytes = W * (size_t)spp * bps;
    size_t need = rowBytes * H;
    size_t have = 0;
    for (int s = 0; s < ti->nStrips; s++) have += ti->stripBytes[s];
    if (have < need) return NULL;
    uint32_t rps = ti->hasRPS && ti->rowsPerStrip ? ti->rowsPerStrip : (uint32_t)H;
    unsigned char *rows = malloc(need);
    if (!rows) return NULL;
    for (int s = 0; s < ti->nStrips; s++) {
        uint32_t y0 = (uint32_t)s * rps;
        if (y0 >= H) break;
        uint32_t rowsHere = rps < H - y0 ? rps : (uint32_t)H - y0;
        size_t n = W * rowsHere * (size_t)spp * bps;
        uint32_t off = ti->stripOff[s];
        if (off > len || n > len - off) { free(rows); return NULL; }
        memcpy(rows + (size_t)y0 * rowBytes, p + off, n);
    }
    BOOL gray = ti->photometric == 1;
    size_t outSpp = (size_t)spp;
    size_t outRowBytes = rowBytes;
    unsigned char *out = rows;
    if (!gray && spp == 3 && bps == 1) {
        outSpp = 4;
        outRowBytes = W * 4;
        out = malloc(outRowBytes * H);
        if (!out) { free(rows); return NULL; }
        for (size_t i = 0; i < W * H; i++) {
            out[i * 4] = rows[i * 3];
            out[i * 4 + 1] = rows[i * 3 + 1];
            out[i * 4 + 2] = rows[i * 3 + 2];
            out[i * 4 + 3] = 255;
        }
        free(rows);
    } else if (bps == 2 && ((p[0] == 'M') != hostIsBigEndian())) {
        for (size_t i = 0; i + 1 < need; i += 2) {
            unsigned char t = rows[i];
            rows[i] = rows[i + 1];
            rows[i + 1] = t;
        }
    }
    CGBitmapInfo bi;
    if (spp == 4) {
        /* Host: ExtraSamples 1 = associated, 2 = unassociated; a 4-sample
           page without the tag decodes as unassociated last. */
        int extra = ti->hasExtra ? ti->extra : 2;
        bi = extra == 1 ? (CGBitmapInfo)kCGImageAlphaPremultipliedLast
                        : (CGBitmapInfo)kCGImageAlphaLast;
    } else if (gray) bi = (CGBitmapInfo)kCGImageAlphaNone;
    else bi = bps == 1 ? (CGBitmapInfo)kCGImageAlphaNoneSkipLast : (CGBitmapInfo)kCGImageAlphaNone;
    if (bps == 2) bi |= (CGBitmapInfo)kCGBitmapByteOrder16Host;
    CGColorSpaceRef cs = ti->hasICC ? iccColorSpace(ti->icc, ti->iccLen) : NULL;
    if (cs) {
        CGColorSpaceModel m = CGColorSpaceGetModel(cs);
        if ((gray && m != kCGColorSpaceModelMonochrome) || (!gray && m == kCGColorSpaceModelMonochrome)) {
            CGColorSpaceRelease(cs);
            cs = NULL;
        }
    }
    if (!cs) cs = CGColorSpaceCreateWithName(gray ? kCGColorSpaceGenericGrayGamma2_2 : kCGColorSpaceSRGB);
    if (!cs) cs = gray ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateDeviceRGB();
    CFDataRef imm = CFDataCreate(NULL, out, (CFIndex)(outRowBytes * H));
    CGDataProviderRef dp = imm ? CGDataProviderCreateWithCFData(imm) : NULL;
    CGImageRef result = NULL;
    if (dp) {
        result = CGImageCreate(W, H, bps * 8, outSpp * bps * 8, outRowBytes, cs, bi, dp,
                               NULL, false, kCGRenderingIntentDefault);
        CGDataProviderRelease(dp);
    }
    if (imm) CFRelease(imm);
    CGColorSpaceRelease(cs);
    if (out != rows) free(out);
    else free(rows);
    return result;
}

- (CGImageRef)normalizeImage:(CGImageRef)img index:(unsigned)index
{
    if (!_data || CFDataGetLength(_data) == 0) return img;
    const unsigned char *bytes = CFDataGetBytePtr(_data);
    CFIndex len = CFDataGetLength(_data);
    CFStringRef type = _src ? [_src type] : _sigType;
    if (!type) type = _sigType;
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
        size_t sin16 = (size_t)CGImageGetBitsPerPixel(img) / 8;
        BOOL haveRGBA16 = (info.depth == 16 && sin16 > 0 && rawlen >= (CFIndex)(w * h * sin16) && CGImageGetBitsPerComponent(img) == 16);
        CGImageRef result = img;
        if (haveRGBA16 && (info.ctype == 0 || info.ctype == 2 || info.ctype == 4)) {
            CGBitmapInfo order = (CGBitmapInfo)kCGBitmapByteOrder16Host;
            if (info.ctype == 0 && sin16 >= 2) {
                CFMutableDataRef gray = CFDataCreateMutable(NULL, w * h * 2);
                for (size_t i = 0; i < w * h; i++) CFDataAppendBytes(gray, rgba + i * sin16, 2);
                CGColorSpaceRef cs = png_icc_space(&info, YES);
                if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
                if (!cs) cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 16, 16, w * 2, cs, (CGBitmapInfo)(kCGImageAlphaNone | order), gray);
                CGColorSpaceRelease(cs); CFRelease(gray);
            } else if (info.ctype == 2 && sin16 >= 6) {
                CFMutableDataRef rgb = CFDataCreateMutable(NULL, w * h * 6);
                for (size_t i = 0; i < w * h; i++) CFDataAppendBytes(rgb, rgba + i * sin16, 6);
                CGColorSpaceRef cs = png_icc_space(&info, NO);
                if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
                if (!cs) cs = CGColorSpaceCreateDeviceRGB();
                result = recreate_image(img, 16, 48, w * 6, cs, (CGBitmapInfo)(kCGImageAlphaNone | order), rgb);
                CGColorSpaceRelease(cs); CFRelease(rgb);
            } else if (info.ctype == 4 && sin16 >= 4) {
                CFMutableDataRef ga = CFDataCreateMutable(NULL, w * h * 4);
                for (size_t i = 0; i < w * h; i++) {
                    unsigned char ga2[4] = { rgba[i * sin16], rgba[i * sin16 + 1], rgba[i * sin16 + sin16 - 2], rgba[i * sin16 + sin16 - 1] };
                    CFDataAppendBytes(ga, ga2, 4);
                }
                CGColorSpaceRef cs = png_icc_space(&info, YES);
                if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
                if (!cs) cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 16, 32, w * 4, cs, (CGBitmapInfo)(kCGImageAlphaLast | order), ga);
                CGColorSpaceRelease(cs); CFRelease(ga);
            }
        } else if (haveRGBA16 && info.ctype == 6 && sin16 >= 8) {
            CGColorSpaceRef cs = png_icc_space(&info, NO);
            if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs) cs = CGColorSpaceCreateDeviceRGB();
            result = recreate_image(img, CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                    CGImageGetBytesPerRow(img), cs, CGImageGetBitmapInfo(img), raw);
            CGColorSpaceRelease(cs);
        } else if (info.ctype == 2 && haveRGBA) {
            /* Host PNG decode carries the sRGB colour space (no iCCP). */
            CGColorSpaceRef cs = png_icc_space(&info, NO);
            if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs) cs = CGColorSpaceCreateDeviceRGB();
            result = recreate_image(img, 8, 32, w * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipLast, raw);
            CGColorSpaceRelease(cs);
        } else if (info.ctype == 6 && haveRGBA) {
            CGColorSpaceRef cs = png_icc_space(&info, NO);
            if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs) cs = CGColorSpaceCreateDeviceRGB();
            result = recreate_image(img, 8, 32, w * 4, cs, (CGBitmapInfo)(CGImageGetBitmapInfo(img) & kCGBitmapAlphaInfoMask), raw);
            CGColorSpaceRelease(cs);
        } else if (info.ctype == 0 && haveRGBA) {
            CFMutableDataRef gray = CFDataCreateMutable(NULL, w * h);
            for (size_t i = 0; i < w * h; i++) { unsigned char g = rgba[i * 4]; CFDataAppendBytes(gray, &g, 1); }
            CGColorSpaceRef cs = png_icc_space(&info, YES);
            if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
            if (!cs) cs = CGColorSpaceCreateDeviceGray();
            result = recreate_image(img, 8, 8, w, cs, (CGBitmapInfo)kCGImageAlphaNone, gray);
            CGColorSpaceRelease(cs); CFRelease(gray);
        } else if (info.ctype == 0 && info.depth == 8 && CGImageGetBitsPerPixel(img) == 8) {
            /* The PNG decoder keeps 8-bit gray as one sample per pixel. */
            size_t bpr = CGImageGetBytesPerRow(img);
            if (bpr >= w && rawlen >= (CFIndex)(bpr * h)) {
                CGColorSpaceRef cs = png_icc_space(&info, YES);
                if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
                if (!cs) cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 8, 8, bpr, cs, (CGBitmapInfo)kCGImageAlphaNone, raw);
                CGColorSpaceRelease(cs);
            }
        } else if (info.ctype == 4) {
            CGColorSpaceRef cs = png_icc_space(&info, YES);
            if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
            if (!cs) cs = CGColorSpaceCreateDeviceGray();
            if (haveRGBA) {
                CFMutableDataRef ga = CFDataCreateMutable(NULL, w * h * 2);
                for (size_t i = 0; i < w * h; i++) { unsigned char ga2[2] = { rgba[i * 4], rgba[i * 4 + 3] }; CFDataAppendBytes(ga, ga2, 2); }
                result = recreate_image(img, 8, 16, w * 2, cs, (CGBitmapInfo)kCGImageAlphaLast, ga);
                CFRelease(ga);
            } else if (CGImageGetBitsPerPixel(img) == 16 && rawlen >= (CFIndex)(w * h * 2)) {
                /* The PNG decoder already keeps gray+alpha as two samples. */
                result = recreate_image(img, 8, 16, CGImageGetBytesPerRow(img), cs, (CGBitmapInfo)kCGImageAlphaLast, raw);
            }
            CGColorSpaceRelease(cs);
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
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        if (!cs) cs = CGColorSpaceCreateDeviceRGB();
        BOOL transparent = ((int)index < info.frameCount) ? info.frameTrans[index] : NO;
        CGBitmapInfo bi = (CGBitmapInfo)(transparent ? kCGImageAlphaLast : kCGImageAlphaNoneSkipLast);
        CGImageRef result = recreate_image(img, 8, 32, w * 4, cs, bi, raw);
        CGColorSpaceRelease(cs);
        CFRelease(raw);
        return result;
    }
    if (type && [(NSString *)type isEqualToString:@"public.tiff"]) {
        tiffinfo ti; parse_tiff(bytes, len, &ti);
        if (index == 0) {
            CGImageRef native = tiff_native_image(bytes, (uint32_t)len, &ti);
            if (native) return native;
        }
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
                CGColorSpaceRef cs = ti.hasICC ? iccColorSpace(ti.icc, ti.iccLen) : NULL;
                if (!cs) cs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
                if (!cs) cs = CGColorSpaceCreateDeviceGray();
                result = recreate_image(img, 8, 8, w, cs, (CGBitmapInfo)kCGImageAlphaNone, gray);
                CGColorSpaceRelease(cs);
                CFRelease(gray);
            }
        } else {
            CGColorSpaceRef cs = ti.hasICC ? iccColorSpace(ti.icc, ti.iccLen) : NULL;
            BOOL gray = CGImageGetBitsPerPixel(img) <= 8 ||
                        (CGImageGetColorSpace(img) && CGColorSpaceGetModel(CGImageGetColorSpace(img)) == kCGColorSpaceModelMonochrome);
            if (!cs) cs = gray ? CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2)
                              : CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs) cs = gray ? CGColorSpaceCreateDeviceGray() : CGColorSpaceCreateDeviceRGB();
            CGBitmapInfo bi = CGImageGetBitsPerPixel(img) >= 32 ? (CGBitmapInfo)kCGImageAlphaNoneSkipLast
                                                               : (CGBitmapInfo)kCGImageAlphaNone;
            /* Host: a 4-sample page keeps its declared alpha (ExtraSamples
               1 = associated, 2 = unassociated); without the tag the 4th
               sample is padding. */
            if (CGImageGetBitsPerPixel(img) >= 32 && ti.hasSPP && ti.spp >= 4 && ti.hasExtra) {
                if (ti.extra == 1) bi = (CGBitmapInfo)kCGImageAlphaPremultipliedLast;
                else if (ti.extra == 2) bi = (CGBitmapInfo)kCGImageAlphaLast;
            }
            result = recreate_image(img, CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                    CGImageGetBytesPerRow(img), cs, bi, raw);
            CGColorSpaceRelease(cs);
        }
        CFRelease(raw);
        return result;
    }
    if (type && [(NSString *)type isEqualToString:@"com.microsoft.bmp"]) {
        /* Host keeps an 8-bit palette BMP as an indexed 8bpp image (row
           stride is the width, top-down, palette as stored). */
        if (len >= 54) {
            int32_t bw = (int32_t)(bytes[18] | (bytes[19] << 8) | (bytes[20] << 16) | ((uint32_t)bytes[21] << 24));
            int32_t bh = (int32_t)(bytes[22] | (bytes[23] << 8) | (bytes[24] << 16) | ((uint32_t)bytes[25] << 24));
            uint16_t bitcount = (uint16_t)(bytes[28] | (bytes[29] << 8));
            uint32_t off = (uint32_t)(bytes[10] | (bytes[11] << 8) | (bytes[12] << 16) | ((uint32_t)bytes[13] << 24));
            uint32_t used = (uint32_t)(bytes[46] | (bytes[47] << 8) | (bytes[48] << 16) | ((uint32_t)bytes[49] << 24));
            int32_t ah = bh < 0 ? -bh : bh;
            if (bitcount == 8 && bw > 0 && ah > 0 && used > 0 && used <= 256 && off <= len) {
                size_t stride = ((size_t)bw + 3) & ~(size_t)3;
                if (off + stride * (size_t)ah <= (size_t)len) {
                    unsigned char *idx = malloc((size_t)bw * (size_t)ah);
                    unsigned char *plte = malloc((size_t)used * 3);
                    if (idx && plte) {
                        for (uint32_t i = 0; i < used; i++) {
                            const unsigned char *e = bytes + 54 + (size_t)i * 4;
                            plte[i * 3] = e[2]; plte[i * 3 + 1] = e[1]; plte[i * 3 + 2] = e[0];
                        }
                        for (int32_t y = 0; y < ah; y++) {
                            int32_t sy = bh > 0 ? ah - 1 - y : y;
                            memcpy(idx + (size_t)y * (size_t)bw, bytes + off + (size_t)sy * stride, (size_t)bw);
                        }
                        CFDataRef idata = CFDataCreate(NULL, idx, (CFIndex)((size_t)bw * (size_t)ah));
                        CGDataProviderRef idp = idata ? CGDataProviderCreateWithCFData(idata) : NULL;
                        O2ColorSpaceRef base = O2ColorSpaceCreateDeviceRGB();
                        Class ics = NSClassFromString(@"O2ColorSpace_indexed");
                        id icsObj = (ics && base) ? [[ics alloc] initWithColorSpace:base hival:used - 1 bytes:plte] : nil;
                        if (icsObj && idp) {
                            CGImageRef out = CGImageCreate((size_t)bw, (size_t)ah, 8, 8, (size_t)bw,
                                (CGColorSpaceRef)icsObj, (CGBitmapInfo)kCGImageAlphaNone, idp,
                                NULL, false, kCGRenderingIntentDefault);
                            if (icsObj) [icsObj release];
                            if (base) [base release];
                            if (idp) CGDataProviderRelease(idp);
                            if (idata) CFRelease(idata);
                            free(idx); free(plte);
                            if (out) return out;
                            return img;
                        }
                        if (icsObj) [icsObj release];
                        if (base) [base release];
                        if (idp) CGDataProviderRelease(idp);
                        if (idata) CFRelease(idata);
                    }
                    free(idx); free(plte);
                }
            }
        }
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        if (!raw) return img;
        CGBitmapInfo order = (CGBitmapInfo)(CGImageGetBitmapInfo(img) & kCGBitmapByteOrderMask);
        /* Host BMP decode is sRGB (the source Exif then carries a001). */
        CGColorSpaceRef own = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGColorSpaceRef cs = own ? own : CGImageGetColorSpace(img);
        CGImageRef result = recreate_image(img, CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                           CGImageGetBytesPerRow(img), cs,
                                           (CGBitmapInfo)(kCGImageAlphaNoneSkipLast | order), raw);
        if (own) CGColorSpaceRelease(own);
        CFRelease(raw);
        return result;
    }
    if (type && [(NSString *)type isEqualToString:@"public.jpeg"]) {
        CGImageRef result = img;
        CGColorSpaceRef cur = CGImageGetColorSpace(img);
        int curModel = cur ? CGColorSpaceGetModel(cur) : -1;
        jpeginfo ji; parse_jpeg(bytes, len, &ji);
        CFDataRef icc = ji.hasICC ? jpeg_icc_profile(bytes, len) : NULL;
        CGColorSpaceRef ics = icc ? iccColorSpace(CFDataGetBytePtr(icc), (size_t)CFDataGetLength(icc)) : NULL;
        CGDataProviderRef prov = CGImageGetDataProvider(img);
        CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
        if (raw && ji.components == 1 && CGImageGetBitsPerComponent(img) == 8) {
            /* The decoder expands gray JPEG to RGB; a one-component scan
               means the samples are true gray. Host: the embedded gray
               profile when there is one, GenericGrayGamma2_2 otherwise. */
            CGColorSpaceRef gcs = (ics && CGColorSpaceGetModel(ics) == kCGColorSpaceModelMonochrome) ? ics : NULL;
            BOOL ownGcs = NO;
            if (!gcs) { gcs = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2); ownGcs = YES; }
            if (!gcs) { gcs = CGColorSpaceCreateDeviceGray(); ownGcs = YES; }
            size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
            size_t bpp = CGImageGetBitsPerPixel(img) / 8;
            if (bpp >= 1 && CFDataGetLength(raw) >= (CFIndex)(w * h * bpp)) {
                CFMutableDataRef gray = CFDataCreateMutable(NULL, w * h);
                const unsigned char *sp = CFDataGetBytePtr(raw);
                for (size_t i = 0; i < w * h; i++) CFDataAppendBytes(gray, sp + i * bpp, 1);
                result = recreate_image(img, 8, 8, w, gcs, (CGBitmapInfo)kCGImageAlphaNone, gray);
                CFRelease(gray);
            }
            if (ownGcs) CGColorSpaceRelease(gcs);
        } else if (raw && (curModel == kCGColorSpaceModelRGB || curModel == kCGColorSpaceModelMonochrome)) {
            CGColorSpaceRef cs = NULL;
            if (ics && CGColorSpaceGetModel(ics) == curModel) cs = (CGColorSpaceRef)CFRetain(ics);
            else if (curModel == kCGColorSpaceModelRGB) cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            if (!cs && curModel == kCGColorSpaceModelRGB) cs = CGColorSpaceCreateDeviceRGB();
            if (cs) {
                result = recreate_image(img, CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
                                        CGImageGetBytesPerRow(img), cs, CGImageGetBitmapInfo(img), raw);
                CGColorSpaceRelease(cs);
            }
        }
        if (raw) CFRelease(raw);
        if (ics) CGColorSpaceRelease(ics);
        if (icc) CFRelease(icc);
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
    if (!data) return NULL;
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
    if (w && w->_jpegWedge) return NULL;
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

static CGImageRef render_thumbnail(CGImageRef img, size_t w0, size_t h0,
                                   size_t dw, size_t dh, size_t tw, size_t th,
                                   int orient, CGBitmapInfo fmt, size_t bpc,
                                   CGColorSpaceRef srcCS)
{
    size_t row = tw * 4 * bpc / 8;
    unsigned char *buf = calloc(th, row);
    /* Host renders thumbnails in the source image's own colour space (sRGB
       for the probed formats), not a generic device space. */
    CGColorSpaceRef cs = srcCS;
    if (cs && CGColorSpaceGetModel(cs) == kCGColorSpaceModelRGB) CFRetain(cs);
    else cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = buf ? CGBitmapContextCreate(buf, tw, th, bpc, row, cs, fmt) : NULL;
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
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
    return out;
}

/* Host thumbnail format (measured for JPEG/GIF/APNG/PNG16): 8bpc renders
   to XRGB, or ARGB when the normalized image carries alpha; 16bpc renders
   to RGBX/RGBA in host byte order. */
static CGBitmapInfo thumbnail_format(CGImageRef raw, CGImageAlphaInfo alpha, size_t *bpcOut)
{
    size_t bpc = CGImageGetBitsPerComponent(raw);
    BOOL hasAlpha = alpha == kCGImageAlphaLast || alpha == kCGImageAlphaFirst ||
                    alpha == kCGImageAlphaPremultipliedLast || alpha == kCGImageAlphaPremultipliedFirst;
    *bpcOut = bpc;
    if (bpc == 16)
        return (CGBitmapInfo)((hasAlpha ? kCGImageAlphaPremultipliedLast : kCGImageAlphaNoneSkipLast) |
                              kCGBitmapByteOrder16Host);
    if (bpc == 8)
        return (CGBitmapInfo)(hasAlpha ? kCGImageAlphaPremultipliedFirst : kCGImageAlphaNoneSkipFirst);
    return CGImageGetBitmapInfo(raw);
}

CGImageRef CGImageSourceCreateThumbnailAtIndex(CGImageSourceRef source, size_t index, CFDictionaryRef options)
{
    _F29ImageSource *w = as_wrapper(source);
    int maxpx = 0;
    BOOL always = NO, ifAbsent = NO, transform = NO;
    if (options) {
        CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(options, kCGImageSourceThumbnailMaxPixelSize);
        if (n) {
            if (CFGetTypeID(n) == CFNumberGetTypeID()) CFNumberGetValue(n, kCFNumberIntType, &maxpx);
            if (maxpx < 0) maxpx = 0; /* host: negative max behaves as unscaled */
        }
        always = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailFromImageAlways) == kCFBooleanTrue;
        ifAbsent = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailFromImageIfAbsent) == kCFBooleanTrue;
        transform = CFDictionaryGetValue(options, kCGImageSourceCreateThumbnailWithTransform) == kCFBooleanTrue;
    }
    /* Fast path: libjpeg-turbo IDCT subsampled decode (1/2, 1/4, 1/8) for JPEG thumbnails */
    if (w && w->_data && w->_sigType && CFEqual(w->_sigType, CFSTR("public.jpeg")) &&
        index == 0 && maxpx > 0 && (always || ifAbsent || maxpx > 0)) {
        const uint8_t *jbytes = CFDataGetBytePtr(w->_data);
        size_t jlen = (size_t)CFDataGetLength(w->_data);
        int orient = 1;
        if (transform) {
            const uint8_t *et = NULL;
            size_t el = 0;
            if (_iio_extract_jpeg_exif(jbytes, jlen, &et, &el)) {
                CFMutableDictionaryRef td = NULL;
                if (_iio_parse_exif_tiff_block(et, el, &td, NULL, NULL) && td) {
                    CFNumberRef on = (CFNumberRef)CFDictionaryGetValue(td, CFSTR("Orientation"));
                    if (on) CFNumberGetValue(on, kCFNumberIntType, &orient);
                    CFRelease(td);
                }
            }
        }
        CGImageRef out = _iio_jpeg_decode_idct_thumbnail(jbytes, jlen, maxpx, transform ? orient : 1);
        if (out) return out;
    }
    CGImageRef img = CGImageSourceCreateImageAtIndex(source, index, NULL);
    if (!img) return NULL;
    size_t w0 = CGImageGetWidth(img), h0 = CGImageGetHeight(img);
    CGImageAlphaInfo alpha0 = CGImageGetAlphaInfo(img);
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
    /* Host: Always with no max pixel size returns the normalized image. */
    if (maxpx == 0 && always) return img;
    CGColorSpaceRef srcCS = CGImageGetColorSpace(img);
    if (srcCS) CFRetain(srcCS);
    CGImageRelease(img);
    /* Our GIF decoder zeroes background-colour pixels; normalize restores
       them (the host's raw thumbnail keeps the background colour). */
    BOOL gif = w && w->_sigType && CFEqual((CFStringRef)w->_sigType, CFSTR("com.compuserve.gif"));
    CGImageRef raw = w ? [w createImageAtIndex:(unsigned)index options:NULL normalize:gif] : NULL;
    if (!raw) { if (srcCS) CFRelease(srcCS); return CGImageSourceCreateImageAtIndex(source, index, NULL); }
    size_t bpc = 0;
    CGBitmapInfo fmt = thumbnail_format(raw, alpha0, &bpc);
    BOOL rotate = (transform && orient >= 2 && orient <= 8);
    BOOL needScale = (maxpx > 0 && (dw > (size_t)maxpx || dh > (size_t)maxpx));
    if (!needScale && !rotate &&
        CGImageGetBitsPerComponent(raw) == bpc && CGImageGetBitmapInfo(raw) == fmt)
        { if (srcCS) CFRelease(srcCS); return raw; }
    double scale = (double)maxpx / (double)(dw > dh ? dw : dh);
    if (scale > 1) scale = 1;
    size_t tw = needScale ? (size_t)rint(dw * scale) : dw;
    size_t th = needScale ? (size_t)rint(dh * scale) : dh;
    if (!tw) tw = 1;
    if (!th) th = 1;
    CGImageRef out = render_thumbnail(raw, w0, h0, dw, dh, tw, th, rotate ? orient : 1, fmt, bpc, srcCS);
    if (srcCS) CFRelease(srcCS);
    CGImageRelease(raw);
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

int32_t CGImageSourceCanAnimate(CGImageSourceRef source)
{
    _F29ImageSource *w = as_wrapper(source);
    if (!w || !w->_data || CFDataGetLength(w->_data) == 0) return -4;
    /* Host: 0 for animation-capable containers (GIF, PNG, WebP, AVIF/AVIS), -4 otherwise. */
    if (w->_sigType && ([(NSString *)w->_sigType isEqualToString:@"com.compuserve.gif"] ||
                        [(NSString *)w->_sigType isEqualToString:@"public.png"] ||
                        [(NSString *)w->_sigType isEqualToString:@"org.webmproject.webp"] ||
                        [(NSString *)w->_sigType isEqualToString:@"public.avif"] ||
                        [(NSString *)w->_sigType isEqualToString:@"public.avis"])) return 0;
    return -4;
}

int32_t CGImageSourceSetAllowableTypes(CFArrayRef allowableTypes)
{
    if (g_allowableTypesSet || !allowableTypes) return -50;
    g_allowableTypes = (CFArrayRef)CFRetain(allowableTypes);
    g_allowableTypesSet = YES;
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
    if (CFStringGetLength(extension) == 0) {
        CFStringRef t = CFStringCreateWithCString(NULL, "public.jpeg", kCFStringEncodingUTF8);
        return t ? (CFStringRef)CFBridgingRelease(t) : NULL;
    }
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
    NSMutableArray *_quals;
}
- (id)initWithNS:(CFStringRef)ns prefix:(CFStringRef)prefix name:(CFStringRef)name type:(int)type value:(CFTypeRef)value;
- (id)initWithNS:(CFStringRef)ns prefix:(CFStringRef)prefix name:(CFStringRef)name type:(int)type value:(CFTypeRef)value quals:(NSArray *)quals;
@end

@implementation _F84MetaTag
- (id)initWithNS:(CFStringRef)ns prefix:(CFStringRef)prefix name:(CFStringRef)name type:(int)type value:(CFTypeRef)value
{
    return [self initWithNS:ns prefix:prefix name:name type:type value:value quals:nil];
}
- (id)initWithNS:(CFStringRef)ns prefix:(CFStringRef)prefix name:(CFStringRef)name type:(int)type value:(CFTypeRef)value quals:(NSArray *)quals
{
    self = [super init];
    if (self) {
        _ns = ns ? (CFStringRef)CFRetain(ns) : NULL;
        _prefix = prefix ? (CFStringRef)CFRetain(prefix) : NULL;
        _name = name ? (CFStringRef)CFRetain(name) : NULL;
        _type = type;
        _value = value ? (CFTypeRef)CFRetain(value) : NULL;
        _quals = quals ? [[NSMutableArray alloc] initWithArray:quals] : nil;
    }
    return self;
}
- (void)dealloc
{
    if (_ns) CFRelease(_ns);
    if (_prefix) CFRelease(_prefix);
    if (_name) CFRelease(_name);
    if (_value) CFRelease(_value);
    [_quals release];
    [super dealloc];
}
@end

static const CFStringRef kF92NSIIO = (CFStringRef)@"http://ns.apple.com/ImageIO/1.0/";
static const CFStringRef kF92NSXML = (CFStringRef)@"http://www.w3.org/XML/1998/namespace";

@interface _F84Metadata : NSObject {
    @public
    NSMutableArray *_tags;
    NSMutableDictionary *_prefixToNS;
    NSMutableDictionary *_nsToPrefixEver;
    BOOL _conflictReported;
}
@end

@implementation _F84Metadata
- (id)init
{
    self = [super init];
    if (self) {
        _tags = [[NSMutableArray alloc] init];
        _prefixToNS = [[NSMutableDictionary alloc] init];
        _nsToPrefixEver = [[NSMutableDictionary alloc] init];
        struct { CFStringRef ns; const char *px; } bi[] = {
            {kCGImageMetadataNamespaceExif, "exif"},
            {kCGImageMetadataNamespaceExifAux, "aux"},
            {kCGImageMetadataNamespaceExifEX, "exifEX"},
            {kCGImageMetadataNamespaceDublinCore, "dc"},
            {kCGImageMetadataNamespaceIPTCCore, "Iptc4xmpCore"},
            {kCGImageMetadataNamespaceIPTCExtension, "Iptc4xmpExt"},
            {kCGImageMetadataNamespacePhotoshop, "photoshop"},
            {kCGImageMetadataNamespaceTIFF, "tiff"},
            {kCGImageMetadataNamespaceXMPBasic, "xmp"},
            {kCGImageMetadataNamespaceXMPRights, "xmpRights"},
            {kF92NSIIO, "iio"},
        };
        for (unsigned i = 0; i < sizeof bi / sizeof bi[0]; i++) {
            NSString *px = [NSString stringWithUTF8String:bi[i].px];
            [_prefixToNS setObject:(id)bi[i].ns forKey:px];
            [_nsToPrefixEver setObject:px forKey:(id)bi[i].ns];
        }
    }
    return self;
}
- (void)dealloc { [_tags release]; [_prefixToNS release]; [_nsToPrefixEver release]; [super dealloc]; }
@end

static CFStringRef f84_cstr(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }

static void f92_appendFmtXXX(CFMutableStringRef out, const char *fmt, ...)
{
    char buf[2048];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    CFStringRef cs = CFStringCreateWithCString(NULL, buf, kCFStringEncodingUTF8);
    if (cs) { CFStringAppend(out, cs); CFRelease(cs); }
}

static BOOL f92_streq(CFStringRef a, CFStringRef b)
{
    if (!a || !b) return a == b;
    return CFStringCompare(a, b, 0) == kCFCompareEqualTo;
}
static BOOL f92_cstreq(CFStringRef a, const char *b)
{
    if (!a || !b) return a == NULL && b == NULL;
    char buf[1024];
    if (!CFStringGetCString(a, buf, sizeof buf, kCFStringEncodingUTF8)) return NO;
    return strcmp(buf, b) == 0;
}

static void f84_meta_add(_F84Metadata *md, CFStringRef ns, const char *prefix, const char *name, int type, CFTypeRef value)
{
    CFStringRef px = f84_cstr(prefix), nm = f84_cstr(name);
    _F84MetaTag *t = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:type value:value];
    if (px) CFRelease(px);
    if (nm) CFRelease(nm);
    if (value) CFRelease(value);
    if (t) { [md->_tags addObject:t]; [t release]; }
}

static _F84Metadata *f84_meta_from_tiffinfo(tiffinfo *ti, BOOL gpsRefTag, BOOL fileTags)
{
    _F84Metadata *md = [[_F84Metadata alloc] init];
    char buf[128];
    if (ti->hasOrientation) {
        snprintf(buf, sizeof buf, "%d", ti->orientation);
        f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "Orientation", 1, f84_cstr(buf));
    }
    /* Host: a TIFF file also exposes the mandatory IFD tags as metadata. */
    if (fileTags && ti->hasCompression) {
        snprintf(buf, sizeof buf, "%d", ti->compression);
        f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "Compression", 1, f84_cstr(buf));
    }
    if (fileTags && ti->hasPhotometric) {
        snprintf(buf, sizeof buf, "%d", ti->photometric);
        f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "PhotometricInterpretation", 1, f84_cstr(buf));
    }
    if (fileTags && ti->hasResUnit) {
        snprintf(buf, sizeof buf, "%d", ti->resUnit);
        f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "ResolutionUnit", 1, f84_cstr(buf));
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
    if (ti->hasMake) f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "Make", 1, f84_cstr(ti->make));
    if (ti->hasModel) f84_meta_add(md, kCGImageMetadataNamespaceTIFF, "tiff", "Model", 1, f84_cstr(ti->model));
    if (ti->hasColorSpace) {
        snprintf(buf, sizeof buf, "%d", ti->colorSpace);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "ColorSpace", 1, f84_cstr(buf));
    }
    if (ti->hasPixelX) {
        snprintf(buf, sizeof buf, "%u", ti->pixelX);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "PixelXDimension", 1, f84_cstr(buf));
    }
    if (ti->hasPixelY) {
        snprintf(buf, sizeof buf, "%u", ti->pixelY);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "PixelYDimension", 1, f84_cstr(buf));
    }
    /* Host: only the PNG path (XMP-backed) exposes GPSLatitudeRef as a tag;
       JPEG and TIFF fold the ref into GPSLatitude. */
    if (ti->hasLatRef && gpsRefTag) f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "GPSLatitudeRef", 1, f84_cstr(ti->latRef));
    if (ti->hasLat) {
        char vb[64];
        if (ti->lat[2] != 0) snprintf(vb, sizeof vb, "%g,%g,%g%s", ti->lat[0], ti->lat[1], ti->lat[2], ti->latRef);
        else snprintf(vb, sizeof vb, "%g,%g%s", ti->lat[0], ti->lat[1], ti->latRef);
        f84_meta_add(md, kCGImageMetadataNamespaceExif, "exif", "GPSLatitude", 1, f84_cstr(vb));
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
    BOOL isPNG = NO, isTIFF = NO;
    const unsigned char *pngXMP = NULL;
    uint32_t pngXMPLen = 0;
    memset(&ti, 0, sizeof ti);
    if ((int)index < 64 && w->_data && CFDataGetLength(w->_data) > 0) {
        const unsigned char *bytes = CFDataGetBytePtr(w->_data);
        CFIndex len = CFDataGetLength(w->_data);
        CFStringRef type = w->_src ? [w->_src type] : w->_sigType;
        isPNG = type && [(NSString *)type isEqualToString:@"public.png"];
        isTIFF = type && [(NSString *)type isEqualToString:@"public.tiff"];
        if (type && [(NSString *)type isEqualToString:@"public.jpeg"]) {
            jpeginfo ji; parse_jpeg(bytes, len, &ji);
            if (ji.hasExif) ti = ji.exif;
            size_t jpos = 2;
            while (jpos + 4 <= (size_t)len && bytes[jpos] == 0xFF) {
                uint8_t mk = bytes[jpos + 1];
                if (mk == 0xFF) { jpos++; continue; }
                if (mk == 0xDA || mk == 0xD9) break;
                if (mk == 0x01 || (mk >= 0xD0 && mk <= 0xD8)) { jpos += 2; continue; }
                uint16_t sl = (uint16_t)(((uint16_t)bytes[jpos + 2] << 8) | bytes[jpos + 3]);
                if (sl < 2 || jpos + 2 + sl > (size_t)len) break;
                if (mk == 0xE1 && sl > 31 && memcmp(bytes + jpos + 4, "http://ns.adobe.com/xap/1.0/\0", 29) == 0) {
                    pngXMP = bytes + jpos + 4 + 29;
                    pngXMPLen = (uint32_t)(sl - 2 - 29);
                    break;
                }
                jpos += 2 + sl;
            }
        } else if (type && [(NSString *)type isEqualToString:@"public.png"]) {
            pnginfo pi; parse_png(bytes, len, &pi);
            if (index == 0 && pi.exif) parse_tiff(pi.exif, pi.exifLen, &ti);
            if (index == 0 && pi.xmp) { pngXMP = pi.xmp; pngXMPLen = pi.xmpLen; }
        } else if (type && [(NSString *)type isEqualToString:@"org.webmproject.webp"]) {
            CFDataRef wx = _iio_webp_copy_xmp(bytes, (size_t)len);
            if (wx) {
                CGImageMetadataRef xm = CGImageMetadataCreateFromXMPData(wx);
                CFRelease(wx);
                if (xm) return xm;
            }
        } else if (type && [(NSString *)type isEqualToString:@"public.avif"]) {
            CFDataRef ax = _iio_avif_copy_xmp(bytes, (size_t)len);
            if (ax) {
                CGImageMetadataRef xm = CGImageMetadataCreateFromXMPData(ax);
                CFRelease(ax);
                if (xm) return xm;
            }
        } else if (type && [(NSString *)type isEqualToString:@"public.tiff"]) {
            tiffinfo pages[16];
            int np = parse_tiff_pages(bytes, (uint32_t)len, pages, 16);
            if (np > 0 && (int)index < np) ti = pages[index];
        }
    }
    _F84Metadata *md = f84_meta_from_tiffinfo(&ti, isPNG, isTIFF);
    /* A PNG XMP packet contributes its tags, first writer wins: the EXIF
       paths already present keep their values and XMP adds the rest
       (iio:hasXMP comes from the XMP parser itself). */
    if (md && pngXMP && pngXMPLen) {
        CFDataRef xd = CFDataCreate(NULL, pngXMP, (CFIndex)pngXMPLen);
        CGImageMetadataRef xm = xd ? CGImageMetadataCreateFromXMPData(xd) : NULL;
        if (xd) CFRelease(xd);
        _F84Metadata *xmd = as_meta(xm);
        if (xmd) {
            for (_F84MetaTag *t in xmd->_tags) {
                BOOL seen = NO;
                for (_F84MetaTag *e in md->_tags)
                    if (e->_prefix && t->_prefix && e->_name && t->_name &&
                        CFEqual(e->_prefix, t->_prefix) && CFEqual(e->_name, t->_name)) { seen = YES; break; }
                if (!seen) [md->_tags addObject:t];
            }
        }
        if (xm) CFRelease(xm);
    }
    return (CGImageMetadataRef)md;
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

/* ---------- scalar conversion (host: numbers/bools become strings) ---------- */
static BOOL f92_isScalar(CFTypeRef v)
{
    if (!v) return NO;
    CFTypeID id = CFGetTypeID(v);
    return id == CFStringGetTypeID() || id == CFNumberGetTypeID() || id == CFBooleanGetTypeID();
}
static CFStringRef f92_stringifyScalar(CFTypeRef v)
{
    if (!v) return NULL;
    CFTypeID id = CFGetTypeID(v);
    if (id == CFStringGetTypeID()) return (CFStringRef)CFRetain(v);
    if (id == CFBooleanGetTypeID()) return f84_cstr(CFBooleanGetValue((CFBooleanRef)v) ? "True" : "False");
    if (id == CFNumberGetTypeID()) {
        CFNumberType nt = CFNumberGetType((CFNumberRef)v);
        char buf[128];
        if (nt == kCFNumberFloat32Type || nt == kCFNumberFloat64Type || nt == kCFNumberFloatType || nt == kCFNumberDoubleType || nt == kCFNumberCGFloatType) {
            double d = 0;
            CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
            snprintf(buf, sizeof buf, "%.17g", d);
        } else {
            long long s = 0;
            CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &s);
            snprintf(buf, sizeof buf, "%lld", s);
        }
        return f84_cstr(buf);
    }
    return NULL;
}

/* Convert a CFArray value to stored form: string elements become sub-tags
   named "[i]", tag elements are kept, other elements are kept raw. */
static CFArrayRef f92_convertArray(CFStringRef ns, CFStringRef prefix, CFArrayRef arr)
{
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFIndex n = CFArrayGetCount(arr);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef e = CFArrayGetValueAtIndex(arr, i);
        if (!e) continue;
        if (CFGetTypeID(e) == CGImageMetadataTagGetTypeID() && as_tag((CGImageMetadataTagRef)e)) {
            CFArrayAppendValue(out, e);
        } else if (CFGetTypeID(e) == CFStringGetTypeID()) {
            char nm[32]; snprintf(nm, sizeof nm, "[%ld]", (long)i);
            CFStringRef nms = f84_cstr(nm);
            _F84MetaTag *sub = [[_F84MetaTag alloc] initWithNS:ns prefix:prefix name:nms type:1 value:e];
            if (nms) CFRelease(nms);
            if (sub) { CFArrayAppendValue(out, sub); [sub release]; }
        } else {
            CFArrayAppendValue(out, e);
        }
    }
    return out;
}
static CFDictionaryRef f92_convertDict(CFStringRef ns, CFStringRef prefix, CFDictionaryRef dict)
{
    CFMutableDictionaryRef out = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFIndex n = CFDictionaryGetCount(dict);
    if (n > 0 && n <= 512) {
        CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * n);
        CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * n);
        if (keys && vals) {
            CFDictionaryGetKeysAndValues(dict, (const void **)keys, (const void **)vals);
            for (CFIndex i = 0; i < n; i++) {
                CFTypeRef val = vals[i];
                if (!val) continue;
                if (CFGetTypeID(val) == CGImageMetadataTagGetTypeID() && as_tag((CGImageMetadataTagRef)val)) {
                    CFDictionarySetValue(out, keys[i], val);
                } else if (CFGetTypeID(val) == CFStringGetTypeID()) {
                    _F84MetaTag *sub = [[_F84MetaTag alloc] initWithNS:ns prefix:prefix name:keys[i] type:1 value:val];
                    if (sub) { CFDictionarySetValue(out, keys[i], sub); [sub release]; }
                } else {
                    CFDictionarySetValue(out, keys[i], val);
                }
            }
        }
        free(keys); free(vals);
    }
    return out;
}

/* Deep copy of a tag (value arrays/dicts of tags are copied recursively). */
static _F84MetaTag *f92_tagDeepCopy(_F84MetaTag *t)
{
    if (!t) return nil;
    CFTypeRef newVal = NULL;
    if (t->_value) {
        CFTypeID vid = CFGetTypeID(t->_value);
        if (vid == CFArrayGetTypeID()) {
            CFMutableArrayRef na = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
            CFIndex n = CFArrayGetCount((CFArrayRef)t->_value);
            for (CFIndex i = 0; i < n; i++) {
                CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)t->_value, i);
                _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
                if (et) {
                    _F84MetaTag *ec = f92_tagDeepCopy(et);
                    CFArrayAppendValue(na, ec);
                    [ec release];
                } else if (e) {
                    CFArrayAppendValue(na, e);
                }
            }
            newVal = na;
        } else if (vid == CFDictionaryGetTypeID()) {
            CFMutableDictionaryRef nd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFIndex n = CFDictionaryGetCount((CFDictionaryRef)t->_value);
            if (n > 0 && n <= 512) {
                CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * n);
                CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * n);
                if (keys && vals) {
                    CFDictionaryGetKeysAndValues((CFDictionaryRef)t->_value, (const void **)keys, (const void **)vals);
                    for (CFIndex i = 0; i < n; i++) {
                        CFTypeRef val = vals[i];
                        _F84MetaTag *et = (val && CFGetTypeID(val) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)val) : nil;
                        if (et) {
                            _F84MetaTag *ec = f92_tagDeepCopy(et);
                            CFDictionarySetValue(nd, keys[i], ec);
                            [ec release];
                        } else if (val) {
                            CFDictionarySetValue(nd, keys[i], val);
                        }
                    }
                }
                free(keys); free(vals);
            }
            newVal = nd;
        } else {
            newVal = (CFTypeRef)CFRetain(t->_value);
        }
    }
    NSArray *newQuals = nil;
    if (t->_quals && [t->_quals count] > 0) {
        NSMutableArray *mq = [NSMutableArray array];
        for (_F84MetaTag *q in t->_quals) {
            _F84MetaTag *qc = f92_tagDeepCopy(q);
            if (qc) { [mq addObject:qc]; [qc release]; }
        }
        newQuals = mq;
    }
    _F84MetaTag *copy = [[_F84MetaTag alloc] initWithNS:t->_ns prefix:t->_prefix name:t->_name type:t->_type value:newVal quals:newQuals];
    if (newVal) CFRelease(newVal);
    return copy;
}

static void f92_tagSetValue(_F84MetaTag *t, CFTypeRef v)
{
    if (t->_value) CFRelease(t->_value);
    t->_value = v ? (CFTypeRef)CFRetain(v) : NULL;
}
static void f92_tagSetName(_F84MetaTag *t, CFStringRef name)
{
    if (t->_name) CFRelease(t->_name);
    t->_name = name ? (CFStringRef)CFRetain(name) : NULL;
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
    [copy->_tags removeAllObjects];
    for (_F84MetaTag *t in src->_tags) {
        _F84MetaTag *tc = f92_tagDeepCopy(t);
        if (tc) { [copy->_tags addObject:tc]; [tc release]; }
    }
    [copy->_prefixToNS removeAllObjects];
    [copy->_prefixToNS addEntriesFromDictionary:src->_prefixToNS];
    [copy->_nsToPrefixEver removeAllObjects];
    [copy->_nsToPrefixEver addEntriesFromDictionary:src->_nsToPrefixEver];
    copy->_conflictReported = src->_conflictReported;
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
    if (!xmlns || !name || !value) return NULL;
    if (type < kCGImageMetadataTypeString && type != kCGImageMetadataTypeDefault) return NULL;
    if (type > kCGImageMetadataTypeStructure) return NULL;
    CFStringRef px = prefix ? prefix : (CFStringRef)@"";
    CFTypeRef stored = NULL;
    int outType = (int)type;
    CFTypeID vid = CFGetTypeID(value);
    if (type == kCGImageMetadataTypeDefault) {
        if (f92_isScalar(value)) {
            stored = f92_stringifyScalar(value);
            outType = kCGImageMetadataTypeString;
        } else if (vid == CFArrayGetTypeID()) {
            stored = f92_convertArray(xmlns, px, (CFArrayRef)value);
            outType = kCGImageMetadataTypeArrayOrdered;
        } else if (vid == CFDictionaryGetTypeID()) {
            stored = f92_convertDict(xmlns, px, (CFDictionaryRef)value);
            outType = kCGImageMetadataTypeStructure;
        } else {
            return [[_F84MetaTag alloc] initWithNS:xmlns prefix:px name:name type:kCGImageMetadataTypeString value:NULL];
        }
    } else if (type == kCGImageMetadataTypeString) {
        stored = f92_isScalar(value) ? f92_stringifyScalar(value) : NULL;
    } else if (type >= kCGImageMetadataTypeArrayUnordered && type <= kCGImageMetadataTypeAlternateText) {
        stored = (vid == CFArrayGetTypeID()) ? f92_convertArray(xmlns, px, (CFArrayRef)value) : NULL;
    } else if (type == kCGImageMetadataTypeStructure) {
        stored = (vid == CFDictionaryGetTypeID()) ? f92_convertDict(xmlns, px, (CFDictionaryRef)value) : NULL;
    }
    _F84MetaTag *t = [[_F84MetaTag alloc] initWithNS:xmlns prefix:px name:name type:outType value:stored];
    if (stored) CFRelease(stored);
    return (CGImageMetadataTagRef)t;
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
    if (!t || !t->_value) return NULL;
    /* array-typed tags only expose array values; a scalar stored by a
       later SetValueWithPath is visible via the string-value API only */
    if ((t->_type == kCGImageMetadataTypeArrayUnordered || t->_type == kCGImageMetadataTypeArrayOrdered ||
         t->_type == kCGImageMetadataTypeAlternateArray || t->_type == kCGImageMetadataTypeAlternateText) &&
        CFGetTypeID(t->_value) != CFArrayGetTypeID())
        return NULL;
    return (CFTypeRef)CFRetain(t->_value);
}
CGImageMetadataType CGImageMetadataTagGetType(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    return t ? (CGImageMetadataType)t->_type : kCGImageMetadataTypeInvalid;
}
CFArrayRef CGImageMetadataTagCopyQualifiers(CGImageMetadataTagRef tag)
{
    _F84MetaTag *t = as_tag(tag);
    if (!t || !t->_quals || [t->_quals count] == 0) return NULL;
    return (CFArrayRef)[t->_quals copy];
}

/* ---------- registry ---------- */
static CFStringRef f92_registryResolve(_F84Metadata *md, CFStringRef prefix)
{
    if (!md || !prefix) return NULL;
    return (CFStringRef)[md->_prefixToNS objectForKey:(id)prefix];
}
static CFStringRef f92_registryPrefixForNS(_F84Metadata *md, CFStringRef ns)
{
    if (!md || !ns) return NULL;
    for (id key in md->_prefixToNS) {
        if ([md->_prefixToNS objectForKey:key] == (id)ns || f92_streq((CFStringRef)[md->_prefixToNS objectForKey:key], ns))
            return (CFStringRef)key;
    }
    return NULL;
}
static CFErrorRef f92_makeError(long code, CFStringRef msg)
{
    CFMutableDictionaryRef info = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(info, kCFErrorLocalizedDescriptionKey, msg);
    CFErrorRef e = CFErrorCreate(NULL, kCFErrorDomainCGImageMetadata, code, info);
    CFRelease(info);
    return e;
}

bool CGImageMetadataRegisterNamespaceForPrefix(CGMutableImageMetadataRef metadata, CFStringRef xmlns, CFStringRef prefix, CFErrorRef *err)
{
    _F84Metadata *md = as_meta(metadata);
    if (!md) {
        if (err) *err = f92_makeError(kCGImageMetadataErrorBadArgument, CFSTR("metadata must be a non-NULL CGMutableImageMetadataRef."));
        return false;
    }
    if (!xmlns) {
        if (err) *err = f92_makeError(kCGImageMetadataErrorBadArgument, CFSTR("xmlns must be a non-NULL CFStringRef."));
        return false;
    }
    if (!prefix) {
        if (err) *err = f92_makeError(kCGImageMetadataErrorBadArgument, CFSTR("prefix must be a non-NULL CFStringRef."));
        return false;
    }
    CFStringRef curNS = f92_registryResolve(md, prefix);
    NSString *everPx = [md->_nsToPrefixEver objectForKey:(id)xmlns];
    if (curNS && f92_streq(curNS, xmlns)) return true;
    if (curNS && !everPx) {
        /* prefix taken by another namespace; this namespace is new: overwrite */
        [md->_prefixToNS setObject:(id)xmlns forKey:(id)prefix];
        [md->_nsToPrefixEver setObject:(id)prefix forKey:(id)xmlns];
        return true;
    }
    if (curNS && everPx) {
        /* both prefix and namespace already known: no-op success */
        return true;
    }
    if (!curNS && everPx) {
        if (err && !md->_conflictReported) {
            md->_conflictReported = YES;
            CFStringRef msg = CFStringCreateWithFormat(NULL, NULL, CFSTR("Cannot register the prefix '%@', '%@' is already associated with the prefix '%@'."), prefix, xmlns, (CFStringRef)everPx);
            *err = f92_makeError(kCGImageMetadataErrorPrefixConflict, msg);
            if (msg) CFRelease(msg);
        }
        return false;
    }
    [md->_prefixToNS setObject:(id)xmlns forKey:(id)prefix];
    [md->_nsToPrefixEver setObject:(id)prefix forKey:(id)xmlns];
    return true;
}

/* ---------- path parsing ---------- */
typedef struct {
    int kind; /* 1 name, 2 index, 3 lang */
    char *prefix; /* owned, name only, may be NULL */
    char *name;   /* owned, name only */
    long index;
    char *lang;   /* owned, lang only */
    char *qual;   /* owned raw qualifier text after '?', or NULL */
} f92comp;
enum { F92C_NAME = 1, F92C_INDEX = 2, F92C_LANG = 3 };
#define F92_MAXCOMP 32
static void f92_freeComps(f92comp *comps, int n)
{
    for (int i = 0; i < n; i++) { free(comps[i].prefix); free(comps[i].name); free(comps[i].lang); free(comps[i].qual); }
}
static char *f92_dupRange(const char *s, size_t len)
{
    char *r = (char *)malloc(len + 1);
    if (!r) return NULL;
    memcpy(r, s, len); r[len] = 0;
    return r;
}
static BOOL f92_parsePath(CFStringRef path, f92comp *comps, int *outN, BOOL hasParent)
{
    *outN = 0;
    if (!path) return NO;
    char buf[2048];
    if (!CFStringGetCString(path, buf, sizeof buf, kCFStringEncodingUTF8)) return NO;
    for (const char *c = buf; *c; c++) if (*c == ' ' || *c == '\t' || *c == '\n' || *c == '\r') return NO;
    size_t len = strlen(buf);
    if (len == 0) return NO;
    size_t pos = 0;
    if (hasParent && buf[0] == '.') {
        pos = 1;
        if (pos >= len) return NO;
    }
    int n = 0;
    BOOL needName = !hasParent;
    while (pos < len) {
        if (n >= F92_MAXCOMP) { f92_freeComps(comps, n); return NO; }
        memset(&comps[n], 0, sizeof comps[n]);
        if (buf[pos] == '[') {
            if (needName) { f92_freeComps(comps, n); return NO; }
            const char *close = strchr(buf + pos, ']');
            if (!close) { f92_freeComps(comps, n); return NO; }
            size_t clen = (size_t)(close - (buf + pos + 1));
            if (clen == 0) { f92_freeComps(comps, n); return NO; }
            BOOL digits = YES;
            for (size_t i = 0; i < clen; i++) if (buf[pos + 1 + i] < '0' || buf[pos + 1 + i] > '9') digits = NO;
            if (digits) {
                comps[n].kind = F92C_INDEX;
                comps[n].index = strtol(buf + pos + 1, NULL, 10);
                if (comps[n].index < 0) comps[n].index = 0;
            } else {
                BOOL langOk = (buf[pos + 1] >= 'A' && buf[pos + 1] <= 'Z') || (buf[pos + 1] >= 'a' && buf[pos + 1] <= 'z');
                for (size_t i = 0; langOk && i < clen; i++) {
                    char ch = buf[pos + 1 + i];
                    if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_')) langOk = NO;
                }
                if (!langOk) { f92_freeComps(comps, n); return NO; }
                comps[n].kind = F92C_LANG;
                comps[n].lang = f92_dupRange(buf + pos + 1, clen);
            }
            n++;
            pos = (size_t)(close - buf) + 1;
            if (pos < len && buf[pos] == '.') {
                pos++;
                if (pos >= len) { f92_freeComps(comps, n); return NO; }
                needName = YES;
            } else if (pos < len && buf[pos] != '?') {
                /* '?' after bracket: qualifier on indexed element unsupported */
                f92_freeComps(comps, n); return NO;
            } else needName = NO;
            continue;
        }
        /* name segment */
        size_t start = pos;
        while (pos < len && buf[pos] != '.' && buf[pos] != '[' && buf[pos] != '?' && buf[pos] != ']') pos++;
        size_t slen = pos - start;
        if (slen == 0) { f92_freeComps(comps, n); return NO; }
        const char *colon = memchr(buf + start, ':', slen);
        comps[n].kind = F92C_NAME;
        if (colon) {
            size_t plen = (size_t)(colon - (buf + start));
            size_t nlen = slen - plen - 1;
            if (plen == 0 || nlen == 0) { f92_freeComps(comps, n); return NO; }
            if (memchr(buf + start + plen + 1, ':', nlen)) { f92_freeComps(comps, n); return NO; }
            comps[n].prefix = f92_dupRange(buf + start, plen);
            comps[n].name = f92_dupRange(buf + start + plen + 1, nlen);
        } else {
            comps[n].name = f92_dupRange(buf + start, slen);
        }
        if (pos < len && buf[pos] == '?') {
            pos++;
            size_t qstart = pos;
            while (pos < len && buf[pos] != '.' && buf[pos] != '[') pos++;
            if (pos == qstart) { f92_freeComps(comps, n + 1); return NO; }
            comps[n].qual = f92_dupRange(buf + qstart, pos - qstart);
            n++;
            if (pos < len && buf[pos] == '.') {
                /* qualifier only allowed on the final component */
                f92_freeComps(comps, n); return NO;
            }
            needName = NO;
            continue;
        }
        n++;
        if (pos < len && buf[pos] == '.') {
            pos++;
            if (pos >= len) { f92_freeComps(comps, n); return NO; }
            needName = YES;
        } else if (pos < len && buf[pos] == ']') {
            f92_freeComps(comps, n); return NO;
        } else needName = NO;
    }
    if (n == 0) return NO;
    if (!hasParent) {
        if (comps[0].kind != F92C_NAME || !comps[0].prefix) { f92_freeComps(comps, n); return NO; }
    }
    *outN = n;
    return YES;
}

/* ---------- tag containers ---------- */
static _F84MetaTag *f92_findTop(_F84Metadata *md, const char *prefix, const char *name)
{
    for (_F84MetaTag *t in md->_tags) {
        if (!f92_cstreq(t->_name, name)) continue;
        if (prefix && !f92_cstreq(t->_prefix, prefix)) continue;
        return t;
    }
    /* host resolves by name alone when no prefix match exists */
    for (_F84MetaTag *t in md->_tags) {
        if (f92_cstreq(t->_name, name)) return t;
    }
    return nil;
}
static _F84MetaTag *f92_findTopByNS(_F84Metadata *md, CFStringRef ns, CFStringRef name)
{
    for (_F84MetaTag *t in md->_tags) {
        if (t->_ns && ns && f92_streq(t->_ns, ns) && f92_streq(t->_name, name)) return t;
    }
    return nil;
}
static _F84MetaTag *f92_structField(_F84MetaTag *tag, const char *name)
{
    if (!tag || tag->_type != kCGImageMetadataTypeStructure || !tag->_value) return nil;
    if (CFGetTypeID(tag->_value) != CFDictionaryGetTypeID()) return nil;
    CFStringRef key = f84_cstr(name);
    CFTypeRef v = key ? CFDictionaryGetValue((CFDictionaryRef)tag->_value, key) : NULL;
    if (key) CFRelease(key);
    if (v && CFGetTypeID(v) == CGImageMetadataTagGetTypeID()) return as_tag((CGImageMetadataTagRef)v);
    return nil;
}
static CFTypeRef f92_arrayElem(_F84MetaTag *tag, CFIndex idx)
{
    if (!tag || !tag->_value || CFGetTypeID(tag->_value) != CFArrayGetTypeID()) return NULL;
    if (idx < 0 || idx >= CFArrayGetCount((CFArrayRef)tag->_value)) return NULL;
    return CFArrayGetValueAtIndex((CFArrayRef)tag->_value, idx);
}
static CFStringRef f92_elemLangQual(_F84MetaTag *elem)
{
    if (!elem || !elem->_quals) return NULL;
    for (_F84MetaTag *q in elem->_quals) {
        if (q->_ns && f92_streq(q->_ns, kF92NSXML) && f92_cstreq(q->_name, "lang") && q->_value && CFGetTypeID(q->_value) == CFStringGetTypeID())
            return (CFStringRef)q->_value;
    }
    return NULL;
}
static _F84MetaTag *f92_altFind(_F84MetaTag *tag, const char *lang)
{
    if (!tag || tag->_type != kCGImageMetadataTypeAlternateText || !tag->_value) return nil;
    if (CFGetTypeID(tag->_value) != CFArrayGetTypeID()) return nil;
    char bracket[128]; snprintf(bracket, sizeof bracket, "[%s]", lang);
    for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)tag->_value); i++) {
        CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)tag->_value, i);
        _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
        if (!et) continue;
        if (f92_cstreq(et->_name, bracket)) return et;
        CFStringRef lq = f92_elemLangQual(et);
        if (lq && f92_cstreq(lq, lang)) return et;
    }
    return nil;
}
static BOOL f92_isArrayType(int t) { return t == kCGImageMetadataTypeArrayUnordered || t == kCGImageMetadataTypeArrayOrdered || t == kCGImageMetadataTypeAlternateArray; }

static CFStringRef f92_tagStringValue(_F84MetaTag *tag)
{
    if (!tag) return NULL;
    if (tag->_type == kCGImageMetadataTypeString) {
        if (tag->_value && CFGetTypeID(tag->_value) == CFStringGetTypeID()) return (CFStringRef)CFRetain(tag->_value);
        return NULL;
    }
    if (f92_isArrayType(tag->_type) || tag->_type == kCGImageMetadataTypeAlternateText) {
        if (tag->_value && CFGetTypeID(tag->_value) == CFStringGetTypeID()) return (CFStringRef)CFRetain(tag->_value);
        if (!tag->_value || CFGetTypeID(tag->_value) != CFArrayGetTypeID()) return NULL;
        CFIndex n = CFArrayGetCount((CFArrayRef)tag->_value);
        if (n == 0) return NULL;
        _F84MetaTag *chosen = nil;
        if (tag->_type == kCGImageMetadataTypeAlternateText) chosen = f92_altFind(tag, "x-default");
        if (!chosen) {
            CFTypeRef e0 = CFArrayGetValueAtIndex((CFArrayRef)tag->_value, 0);
            if (e0 && CFGetTypeID(e0) == CFStringGetTypeID()) return (CFStringRef)CFRetain(e0);
            chosen = (e0 && CFGetTypeID(e0) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e0) : nil;
            if (!chosen) return NULL;
        }
        return f92_tagStringValue(chosen);
    }
    return NULL;
}

static _F84MetaTag *f92_resolveQual(_F84MetaTag *base, const char *qualRaw)
{
    if (!base || !qualRaw) return nil;
    _F84MetaTag *cur = base;
    char *copy = strdup(qualRaw);
    if (!copy) return nil;
    char *saveptr = NULL;
    for (char *tok = strtok_r(copy, "?", &saveptr); tok; tok = strtok_r(NULL, "?", &saveptr)) {
        char *colon = strchr(tok, ':');
        if (!colon || colon == tok || !colon[1] || !cur->_quals) { free(copy); return nil; }
        *colon = 0;
        _F84MetaTag *found = nil;
        for (_F84MetaTag *q in cur->_quals) {
            if (f92_cstreq(q->_prefix, tok) && f92_cstreq(q->_name, colon + 1)) { found = q; break; }
        }
        if (!found) { free(copy); return nil; }
        cur = found;
    }
    free(copy);
    return cur;
}

/* Walk comps (get mode). Returns borrowed tag or nil. */
static _F84MetaTag *f92_walk(_F84Metadata *md, _F84MetaTag *parent, f92comp *comps, int n)
{
    _F84MetaTag *cur = parent;
    for (int i = 0; i < n; i++) {
        f92comp *c = &comps[i];
        if (c->kind == F92C_NAME) {
            if (i == 0 && !parent) {
                cur = f92_findTop(md, c->prefix, c->name);
                if (!cur) return nil;
            } else if (cur && cur->_type == kCGImageMetadataTypeString && parent && i == 0) {
                /* scalar parent: remaining path resolves to the parent itself */
                return parent;
            } else if (cur && cur->_type == kCGImageMetadataTypeStructure) {
                cur = f92_structField(cur, c->name);
                if (!cur) return nil;
            } else return nil;
        } else if (c->kind == F92C_INDEX) {
            if (!cur || !f92_isArrayType(cur->_type)) return nil;
            CFTypeRef e = f92_arrayElem(cur, c->index);
            if (!e || CFGetTypeID(e) != CGImageMetadataTagGetTypeID()) return nil;
            cur = as_tag((CGImageMetadataTagRef)e);
            if (!cur) return nil;
        } else { /* lang */
            if (!cur) return nil;
            cur = f92_altFind(cur, c->lang);
            if (!cur) return nil;
        }
    }
    return cur;
}

CGImageMetadataTagRef CGImageMetadataCopyTagWithPath(CGImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path)
{
    _F84Metadata *md = as_meta(metadata);
    _F84MetaTag *par = as_tag(parent);
    if (!md || !path) return NULL;
    if (parent && !par) return NULL;
    f92comp comps[F92_MAXCOMP]; int n = 0;
    if (!f92_parsePath(path, comps, &n, par != nil)) return NULL;
    if (!par) {
        CFStringRef px = f84_cstr(comps[0].prefix);
        BOOL ok = px && f92_registryResolve(md, px) != NULL;
        if (px) CFRelease(px);
        if (!ok) { f92_freeComps(comps, n); return NULL; }
    }
    _F84MetaTag *found = f92_walk(md, par, comps, n);
    if (found && comps[n - 1].qual) found = f92_resolveQual(found, comps[n - 1].qual);
    f92_freeComps(comps, n);
    if (!found) return NULL;
    _F84MetaTag *copy = f92_tagDeepCopy(found);
    return (CGImageMetadataTagRef)copy;
}

CFStringRef CGImageMetadataCopyStringValueWithPath(CGImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path)
{
    _F84Metadata *md = as_meta(metadata);
    _F84MetaTag *par = as_tag(parent);
    if (!md || !path) return NULL;
    if (parent && !par) return NULL;
    f92comp comps[F92_MAXCOMP]; int n = 0;
    if (!f92_parsePath(path, comps, &n, par != nil)) return NULL;
    _F84MetaTag *found = f92_walk(md, par, comps, n);
    if (found && comps[n - 1].qual) found = f92_resolveQual(found, comps[n - 1].qual);
    f92_freeComps(comps, n);
    if (!found) return NULL;
    return f92_tagStringValue(found);
}

/* ---------- mutation helpers ---------- */
static _F84MetaTag *f92_newTag(CFStringRef ns, CFStringRef prefix, const char *name, int type, CFTypeRef value)
{
    CFStringRef nm = f84_cstr(name);
    _F84MetaTag *t = [[_F84MetaTag alloc] initWithNS:ns prefix:prefix name:nm type:type value:value];
    if (nm) CFRelease(nm);
    return t;
}
static void f92_dictCopyEntries(CFMutableDictionaryRef dst, CFDictionaryRef src)
{
    if (!src) return;
    CFIndex n = CFDictionaryGetCount(src);
    if (n <= 0 || n > 512) return;
    CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * n);
    CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * n);
    if (!keys || !vals) { free(keys); free(vals); return; }
    CFDictionaryGetKeysAndValues(src, (const void **)keys, (const void **)vals);
    for (CFIndex i = 0; i < n; i++) if (vals[i]) CFDictionarySetValue(dst, keys[i], vals[i]);
    free(keys); free(vals);
}
static void f92_containerSetField(_F84MetaTag *container, _F84MetaTag *field)
{
    CFMutableDictionaryRef nd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (container->_value && CFGetTypeID(container->_value) == CFDictionaryGetTypeID())
        f92_dictCopyEntries(nd, (CFDictionaryRef)container->_value);
    if (field->_name) CFDictionarySetValue(nd, field->_name, field);
    f92_tagSetValue(container, nd);
    CFRelease(nd);
}
static void f92_containerRemoveField(_F84MetaTag *container, const char *name)
{
    CFMutableDictionaryRef nd = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (container->_value && CFGetTypeID(container->_value) == CFDictionaryGetTypeID())
        f92_dictCopyEntries(nd, (CFDictionaryRef)container->_value);
    CFStringRef key = f84_cstr(name);
    if (key) { CFDictionaryRemoveValue(nd, key); CFRelease(key); }
    f92_tagSetValue(container, nd);
    CFRelease(nd);
}
static void f92_arrayReplaceElems(_F84MetaTag *container, CFMutableArrayRef elems)
{
    /* renumber ordered element names to their positions */
    for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)elems); i++) {
        CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)elems, i);
        _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
        if (et && container->_type == kCGImageMetadataTypeArrayOrdered) {
            char nm[32]; snprintf(nm, sizeof nm, "[%ld]", (long)i);
            CFStringRef nms = f84_cstr(nm);
            if (nms) { f92_tagSetName(et, nms); CFRelease(nms); }
        }
    }
    f92_tagSetValue(container, elems);
}
static CFMutableArrayRef f92_arrayMutableCopy(_F84MetaTag *container)
{
    CFMutableArrayRef na = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    if (container->_value && CFGetTypeID(container->_value) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount((CFArrayRef)container->_value);
        for (CFIndex i = 0; i < n; i++) CFArrayAppendValue(na, CFArrayGetValueAtIndex((CFArrayRef)container->_value, i));
    }
    return na;
}
static void f92_setLangQual(_F84MetaTag *elem, const char *lang)
{
    if (!elem->_quals) elem->_quals = [[NSMutableArray alloc] init];
    CFStringRef lv = f84_cstr(lang);
    for (_F84MetaTag *q in elem->_quals) {
        if (q->_ns && f92_streq(q->_ns, kF92NSXML) && f92_cstreq(q->_name, "lang")) {
            if (q->_value) CFRelease(q->_value);
            q->_value = lv ? (CFTypeRef)CFRetain(lv) : NULL;
            if (lv) CFRelease(lv);
            return;
        }
    }
    _F84MetaTag *q = [[_F84MetaTag alloc] initWithNS:kF92NSXML prefix:(CFStringRef)@"xml" name:(CFStringRef)@"lang" type:kCGImageMetadataTypeString value:lv];
    if (lv) CFRelease(lv);
    if (q) { [elem->_quals addObject:q]; [q release]; }
}

/* Value conversion for SetValueWithPath final assignment. Caller handles
   scalar/array; dict becomes NULL (host behavior in this API). */
static CFTypeRef f92_setvConvertStored(_F84MetaTag *target, CFTypeRef value)
{
    if (f92_isScalar(value)) return f92_stringifyScalar(value);
    if (value && CFGetTypeID(value) == CFArrayGetTypeID())
        return f92_convertArray(target ? target->_ns : NULL, target ? target->_prefix : NULL, (CFArrayRef)value);
    return NULL;
}
static BOOL f92_setvValueIsNoop(CFTypeRef value)
{
    if (!value) return YES;
    if (f92_isScalar(value)) return NO;
    CFTypeID id = CFGetTypeID(value);
    return id != CFArrayGetTypeID() && id != CFDictionaryGetTypeID();
}

/* container type required for a tag whose next component is `next` */
static int f92_requiredTypeForNext(f92comp *next)
{
    if (!next) return kCGImageMetadataTypeString;
    if (next->kind == F92C_INDEX) return kCGImageMetadataTypeArrayOrdered;
    if (next->kind == F92C_LANG) return kCGImageMetadataTypeAlternateText;
    return kCGImageMetadataTypeStructure;
}
static BOOL f92_typeMatchesContainer(int type, f92comp *next)
{
    if (!next) return YES;
    if (next->kind == F92C_NAME) return type == kCGImageMetadataTypeStructure;
    if (next->kind == F92C_INDEX) return f92_isArrayType(type);
    return type == kCGImageMetadataTypeAlternateText;
}
static CFTypeRef f92_emptyContainerValue(int type)
{
    if (type == kCGImageMetadataTypeStructure)
        return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
}

static BOOL f92_setWithPath(_F84Metadata *md, _F84MetaTag *parent, f92comp *comps, int n, BOOL isTag, CFTypeRef value, _F84MetaTag *suppliedTag)
{
    /* registry validation for root prefix */
    CFStringRef rootNS = NULL;
    CFStringRef rootPx = NULL;
    if (!parent) {
        rootPx = f84_cstr(comps[0].prefix);
        rootNS = rootPx ? f92_registryResolve(md, rootPx) : NULL;
        if (!rootNS) { if (rootPx) CFRelease(rootPx); return NO; }
    }
    f92comp *last = &comps[n - 1];
    /* qualifier-only set */
    if (last->qual) {
        if (isTag) { if (rootPx) CFRelease(rootPx); return NO; }
        /* resolve base tag without creating */
        f92comp *saveQual = NULL;
        (void)saveQual;
        f92comp sub[F92_MAXCOMP];
        memcpy(sub, comps, sizeof(f92comp) * n);
        char *savedQual = sub[n - 1].qual; sub[n - 1].qual = NULL;
        _F84MetaTag *base = f92_walk(md, parent, sub, n);
        sub[n - 1].qual = savedQual;
        if (rootPx) CFRelease(rootPx);
        if (!base) return YES; /* host: qualifier set with no base tag is a no-op success */
        if (base->_type != kCGImageMetadataTypeString) return YES;
        if (!f92_isScalar(value)) return YES;
        CFStringRef sval = f92_stringifyScalar(value);
        /* split qualifiers on '?' */
        char *copy = strdup(savedQual);
        if (!copy) { if (sval) CFRelease(sval); return YES; }
        char *saveptr = NULL;
        for (char *tok = strtok_r(copy, "?", &saveptr); tok; tok = strtok_r(NULL, "?", &saveptr)) {
            char *colon = strchr(tok, ':');
            if (!colon || colon == tok || !colon[1]) continue;
            *colon = 0;
            CFStringRef qpx = f84_cstr(tok);
            CFStringRef qns = qpx ? f92_registryResolve(md, qpx) : NULL;
            CFStringRef qnm = f84_cstr(colon + 1);
            if (!base->_quals) base->_quals = [[NSMutableArray alloc] init];
            _F84MetaTag *foundQ = nil;
            for (_F84MetaTag *q in base->_quals) {
                if (f92_cstreq(q->_name, colon + 1) && qpx && f92_cstreq(q->_prefix, tok)) { foundQ = q; break; }
            }
            if (foundQ) {
                if (foundQ->_value) CFRelease(foundQ->_value);
                foundQ->_value = sval ? (CFTypeRef)CFRetain(sval) : NULL;
                if (qns && foundQ->_ns && !f92_streq(foundQ->_ns, qns)) {
                    CFRelease(foundQ->_ns); foundQ->_ns = (CFStringRef)CFRetain(qns);
                }
            } else {
                _F84MetaTag *q = [[_F84MetaTag alloc] initWithNS:qns ? qns : qpx prefix:qpx name:qnm type:kCGImageMetadataTypeString value:sval];
                if (q) { [base->_quals addObject:q]; [q release]; }
            }
            if (qpx) CFRelease(qpx);
            if (qnm) CFRelease(qnm);
        }
        free(copy);
        if (sval) CFRelease(sval);
        return YES;
    }
    if (!isTag && f92_setvValueIsNoop(value)) {
        if (rootPx) CFRelease(rootPx);
        return YES;
    }
    if (isTag && !suppliedTag) { if (rootPx) CFRelease(rootPx); return NO; }

    /* Navigate to the container of the final component, creating
       intermediate tags. container==nil means the metadata root. */
    _F84MetaTag *container = parent;
    BOOL containerIsRoot = (parent == nil);
    for (int i = 0; i < n - 1; i++) {
        f92comp *c = &comps[i];
        f92comp *next = &comps[i + 1];
        if (c->kind != F92C_NAME) {
            /* indexed intermediate: descend into existing element */
            if (!container) { if (rootPx) CFRelease(rootPx); return NO; }
            if (c->kind == F92C_INDEX) {
                if (!f92_isArrayType(container->_type)) { if (rootPx) CFRelease(rootPx); return NO; }
                CFTypeRef e = f92_arrayElem(container, c->index);
                _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
                if (!et) { if (rootPx) CFRelease(rootPx); return NO; }
                container = et;
            } else {
                _F84MetaTag *et = f92_altFind(container, c->lang);
                if (!et) { if (rootPx) CFRelease(rootPx); return NO; }
                container = et;
            }
            containerIsRoot = NO;
            continue;
        }
        /* NAME intermediate: ensure a container tag for the rest of the path */
        _F84MetaTag *child = nil;
        if (containerIsRoot) {
            CFStringRef cpx = f84_cstr(c->prefix);
            CFStringRef cns = cpx ? f92_registryResolve(md, cpx) : NULL;
            if (!cns) { if (cpx) CFRelease(cpx); if (rootPx) CFRelease(rootPx); return NO; }
            child = f92_findTop(md, c->prefix, c->name);
            if (!child) {
                int rt = f92_requiredTypeForNext(next);
                CFTypeRef empty = f92_emptyContainerValue(rt);
                child = f92_newTag(cns, cpx, c->name, rt, empty);
                if (empty) CFRelease(empty);
                if (child) { [md->_tags addObject:child]; [child release]; }
            }
            if (cpx) CFRelease(cpx);
        } else {
            if (!container || container->_type != kCGImageMetadataTypeStructure) { if (rootPx) CFRelease(rootPx); return NO; }
            child = f92_structField(container, c->name);
            if (!child) {
                int rt = f92_requiredTypeForNext(next);
                CFTypeRef empty = f92_emptyContainerValue(rt);
                child = f92_newTag(container->_ns, container->_prefix, c->name, rt, empty);
                if (empty) CFRelease(empty);
                if (child) { f92_containerSetField(container, child); [child release]; }
            }
        }
        if (!child) { if (rootPx) CFRelease(rootPx); return NO; }
        if (!f92_typeMatchesContainer(child->_type, next)) { if (rootPx) CFRelease(rootPx); return NO; }
        container = child;
        containerIsRoot = NO;
    }
    if (parent && container == parent && parent->_type == kCGImageMetadataTypeString && n >= 1 && last->kind == F92C_NAME) {
        if (rootPx) CFRelease(rootPx);
        return YES; /* scalar parent quirk */
    }

    BOOL result = NO;
    if (last->kind == F92C_NAME) {
        if (containerIsRoot) {
            _F84MetaTag *existing = f92_findTop(md, last->prefix, last->name);
            if (isTag) {
                if (!existing && suppliedTag) {
                    CFStringRef pns = rootNS;
                    existing = f92_findTopByNS(md, suppliedTag->_ns, suppliedTag->_name);
                    (void)pns;
                }
                _F84MetaTag *stored = f92_tagDeepCopy(suppliedTag);
                if (stored) {
                    CFStringRef nm = f84_cstr(last->name);
                    if (nm) { f92_tagSetName(stored, nm); CFRelease(nm); }
                    if (existing) {
                        NSUInteger idx = [md->_tags indexOfObject:existing];
                        if (idx != NSNotFound) [md->_tags replaceObjectAtIndex:idx withObject:stored];
                    } else {
                        [md->_tags addObject:stored];
                    }
                    [stored release];
                    result = YES;
                }
            } else if (existing) {
                CFTypeRef stored = f92_setvConvertStored(existing, value);
                f92_tagSetValue(existing, stored);
                if (stored) CFRelease(stored);
                result = YES;
            } else {
                result = NO;
            }
            if (!isTag && !existing) {
                CFTypeRef conv = NULL;
                int outType = kCGImageMetadataTypeString;
                if (f92_isScalar(value)) { conv = f92_stringifyScalar(value); outType = kCGImageMetadataTypeString; }
                else if (value && CFGetTypeID(value) == CFArrayGetTypeID()) { conv = f92_convertArray(rootNS, rootPx, (CFArrayRef)value); outType = kCGImageMetadataTypeArrayOrdered; }
                else if (value && CFGetTypeID(value) == CFDictionaryGetTypeID()) { conv = NULL; outType = kCGImageMetadataTypeArrayOrdered; }
                _F84MetaTag *nt = f92_newTag(rootNS, rootPx, last->name, outType, conv);
                if (conv) CFRelease(conv);
                if (nt) { [md->_tags addObject:nt]; [nt release]; result = YES; }
            }
        } else {
            if (!container || container->_type != kCGImageMetadataTypeStructure) {
                result = NO;
            } else {
                _F84MetaTag *existing = f92_structField(container, last->name);
                if (isTag) {
                    _F84MetaTag *stored = f92_tagDeepCopy(suppliedTag);
                    if (stored) {
                        CFStringRef nm = f84_cstr(last->name);
                        if (nm) { f92_tagSetName(stored, nm); CFRelease(nm); }
                        f92_containerSetField(container, stored);
                        [stored release];
                        result = YES;
                    }
                } else if (existing) {
                    CFTypeRef stored = f92_setvConvertStored(existing, value);
                    f92_tagSetValue(existing, stored);
                    if (stored) CFRelease(stored);
                    result = YES;
                } else {
                    CFTypeRef conv = NULL;
                    int outType = kCGImageMetadataTypeString;
                    if (f92_isScalar(value)) { conv = f92_stringifyScalar(value); outType = kCGImageMetadataTypeString; }
                    else if (value && CFGetTypeID(value) == CFArrayGetTypeID()) { conv = f92_convertArray(container->_ns, container->_prefix, (CFArrayRef)value); outType = kCGImageMetadataTypeArrayOrdered; }
                    else if (value && CFGetTypeID(value) == CFDictionaryGetTypeID()) { conv = NULL; outType = kCGImageMetadataTypeArrayOrdered; }
                    _F84MetaTag *nt = f92_newTag(container->_ns, container->_prefix, last->name, outType, conv);
                    if (conv) CFRelease(conv);
                    if (nt) { f92_containerSetField(container, nt); [nt release]; result = YES; }
                }
            }
        }
    } else if (last->kind == F92C_INDEX) {
        if (!container || containerIsRoot || !f92_isArrayType(container->_type)) {
            result = NO;
        } else {
            CFMutableArrayRef elems = f92_arrayMutableCopy(container);
            CFIndex count = CFArrayGetCount((CFArrayRef)elems);
            char nm[32]; snprintf(nm, sizeof nm, "[%ld]", last->index);
            if (last->index < count) {
                CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)elems, (CFIndex)last->index);
                _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
                if (isTag) {
                    _F84MetaTag *stored = f92_tagDeepCopy(suppliedTag);
                    if (stored) {
                        CFStringRef nms = f84_cstr(nm);
                        if (nms) { f92_tagSetName(stored, nms); CFRelease(nms); }
                        CFArraySetValueAtIndex(elems, (CFIndex)last->index, stored);
                        [stored release];
                        result = YES;
                    }
                } else if (et) {
                    CFTypeRef stored = f92_setvConvertStored(et, value);
                    f92_tagSetValue(et, stored);
                    if (stored) CFRelease(stored);
                    result = YES;
                } else {
                    CFTypeRef conv = f92_setvConvertStored(container, value);
                    CFArraySetValueAtIndex(elems, (CFIndex)last->index, conv);
                    if (conv) CFRelease(conv);
                    result = YES;
                }
            } else if (last->index == count) {
                if (isTag) {
                    _F84MetaTag *stored = f92_tagDeepCopy(suppliedTag);
                    if (stored) {
                        CFStringRef nms = f84_cstr(nm);
                        if (nms) { f92_tagSetName(stored, nms); CFRelease(nms); }
                        CFArrayAppendValue(elems, stored);
                        [stored release];
                        result = YES;
                    }
                } else {
                    CFTypeRef conv = NULL;
                    int outType = kCGImageMetadataTypeString;
                    BOOL wrapAsTag = f92_isScalar(value);
                    if (wrapAsTag) { conv = f92_stringifyScalar(value); outType = kCGImageMetadataTypeString; }
                    else if (value && CFGetTypeID(value) == CFArrayGetTypeID()) { conv = f92_convertArray(container->_ns, container->_prefix, (CFArrayRef)value); outType = kCGImageMetadataTypeArrayOrdered; }
                    if (wrapAsTag) {
                        _F84MetaTag *nt = f92_newTag(container->_ns, container->_prefix, nm, outType, conv);
                        if (nt) { CFArrayAppendValue(elems, nt); [nt release]; }
                    } else if (conv) {
                        CFArrayAppendValue(elems, conv);
                    }
                    if (conv) CFRelease(conv);
                    result = YES;
                }
            } else {
                result = NO;
            }
            if (result) f92_arrayReplaceElems(container, elems);
            CFRelease(elems);
        }
    } else { /* LANG final */
        if (!container || containerIsRoot || container->_type != kCGImageMetadataTypeAlternateText) {
            result = NO;
        } else {
            CFMutableArrayRef elems = f92_arrayMutableCopy(container);
            char nm[160]; snprintf(nm, sizeof nm, "[%s]", last->lang);
            _F84MetaTag *existing = f92_altFind(container, last->lang);
            if (existing) {
                CFIndex pos = -1;
                for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)elems); i++) {
                    if (CFArrayGetValueAtIndex((CFArrayRef)elems, i) == (CFTypeRef)existing) { pos = i; break; }
                }
                if (isTag) {
                    _F84MetaTag *stored = f92_tagDeepCopy(suppliedTag);
                    if (stored) {
                        CFStringRef nms = f84_cstr(nm);
                        if (nms) { f92_tagSetName(stored, nms); CFRelease(nms); }
                        f92_setLangQual(stored, last->lang);
                        if (pos >= 0) CFArraySetValueAtIndex(elems, (CFIndex)pos, stored);
                        [stored release];
                        result = YES;
                    }
                } else {
                    CFTypeRef stored = f92_setvConvertStored(existing, value);
                    f92_tagSetValue(existing, stored);
                    if (stored) CFRelease(stored);
                    result = YES;
                }
            } else {
                if (isTag) {
                    _F84MetaTag *stored = f92_tagDeepCopy(suppliedTag);
                    if (stored) {
                        CFStringRef nms = f84_cstr(nm);
                        if (nms) { f92_tagSetName(stored, nms); CFRelease(nms); }
                        f92_setLangQual(stored, last->lang);
                        CFArrayAppendValue(elems, stored);
                        [stored release];
                        result = YES;
                    }
                } else {
                    CFTypeRef conv = NULL;
                    BOOL wrapAsTag = f92_isScalar(value);
                    if (wrapAsTag) conv = f92_stringifyScalar(value);
                    else if (value && CFGetTypeID(value) == CFArrayGetTypeID()) conv = f92_convertArray(container->_ns, container->_prefix, (CFArrayRef)value);
                    if (wrapAsTag) {
                        _F84MetaTag *nt = f92_newTag(container->_ns, container->_prefix, nm, kCGImageMetadataTypeString, conv);
                        if (nt) { f92_setLangQual(nt, last->lang); CFArrayAppendValue(elems, nt); [nt release]; }
                    } else if (conv) {
                        CFArrayAppendValue(elems, conv);
                    }
                    if (conv) CFRelease(conv);
                    result = YES;
                }
            }
            if (result) f92_tagSetValue(container, elems);
            CFRelease(elems);
        }
    }
    if (rootPx) CFRelease(rootPx);
    return result;
}

bool CGImageMetadataSetValueWithPath(CGMutableImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path, CFTypeRef value)
{
    _F84Metadata *md = as_meta(metadata);
    _F84MetaTag *par = as_tag(parent);
    if (!md || !path) return false;
    if (parent && !par) return false;
    f92comp comps[F92_MAXCOMP]; int n = 0;
    if (!f92_parsePath(path, comps, &n, par != nil)) return false;
    BOOL ok = f92_setWithPath(md, par, comps, n, NO, value, nil);
    f92_freeComps(comps, n);
    return ok;
}

bool CGImageMetadataSetTagWithPath(CGMutableImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path, CGImageMetadataTagRef tag)
{
    _F84Metadata *md = as_meta(metadata);
    _F84MetaTag *par = as_tag(parent);
    _F84MetaTag *sup = as_tag(tag);
    if (!md || !path || !sup) return false;
    if (parent && !par) return false;
    f92comp comps[F92_MAXCOMP]; int n = 0;
    if (!f92_parsePath(path, comps, &n, par != nil)) return false;
    BOOL ok = f92_setWithPath(md, par, comps, n, YES, NULL, sup);
    f92_freeComps(comps, n);
    return ok;
}

bool CGImageMetadataRemoveTagWithPath(CGMutableImageMetadataRef metadata, CGImageMetadataTagRef parent, CFStringRef path)
{
    _F84Metadata *md = as_meta(metadata);
    _F84MetaTag *par = as_tag(parent);
    if (!md || !path) return false;
    if (parent && !par) return false;
    f92comp comps[F92_MAXCOMP]; int n = 0;
    if (!f92_parsePath(path, comps, &n, par != nil)) return false;
    if (comps[n - 1].qual) { f92_freeComps(comps, n); return false; }
    if (!par) {
        CFStringRef px = f84_cstr(comps[0].prefix);
        if (!px || !f92_registryResolve(md, px)) { if (px) CFRelease(px); f92_freeComps(comps, n); return false; }
        CFRelease(px);
    }
    /* walk to parent container of final comp */
    _F84MetaTag *container = par;
    BOOL atRoot = (par == nil);
    for (int i = 0; i < n - 1; i++) {
        f92comp *c = &comps[i];
        if (c->kind == F92C_NAME) {
            if (atRoot) {
                container = f92_findTop(md, c->prefix, c->name);
            } else if (container && container->_type == kCGImageMetadataTypeStructure) {
                container = f92_structField(container, c->name);
            } else container = nil;
        } else if (c->kind == F92C_INDEX) {
            CFTypeRef e = (container && f92_isArrayType(container->_type)) ? f92_arrayElem(container, c->index) : NULL;
            container = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
        } else {
            container = container ? f92_altFind(container, c->lang) : nil;
        }
        atRoot = NO;
        if (!container) { f92_freeComps(comps, n); return false; }
    }
    f92comp *last = &comps[n - 1];
    BOOL result = NO;
    if (last->kind == F92C_NAME) {
        if (atRoot) {
            _F84MetaTag *t = f92_findTop(md, last->prefix, last->name);
            if (t) { [md->_tags removeObject:t]; result = YES; }
        } else if (container && container->_type == kCGImageMetadataTypeStructure) {
            if (f92_structField(container, last->name)) { f92_containerRemoveField(container, last->name); result = YES; }
        }
    } else if (last->kind == F92C_INDEX) {
        if (container && f92_isArrayType(container->_type) && container->_value && CFGetTypeID(container->_value) == CFArrayGetTypeID() && last->index < CFArrayGetCount((CFArrayRef)container->_value)) {
            CFMutableArrayRef elems = f92_arrayMutableCopy(container);
            CFArrayRemoveValueAtIndex(elems, (CFIndex)last->index);
            f92_arrayReplaceElems(container, elems);
            CFRelease(elems);
            result = YES;
        }
    } else {
        if (container && container->_type == kCGImageMetadataTypeAlternateText && container->_value && CFGetTypeID(container->_value) == CFArrayGetTypeID()) {
            _F84MetaTag *et = f92_altFind(container, last->lang);
            if (et) {
                CFMutableArrayRef elems = f92_arrayMutableCopy(container);
                for (CFIndex i = 0; i < CFArrayGetCount((CFArrayRef)elems); i++) {
                    if (CFArrayGetValueAtIndex((CFArrayRef)elems, i) == (CFTypeRef)et) { CFArrayRemoveValueAtIndex(elems, i); break; }
                }
                f92_tagSetValue(container, elems);
                CFRelease(elems);
                result = YES;
            }
        }
    }
    f92_freeComps(comps, n);
    return result;
}

/* ---------- CGImageProperties mapping ---------- */
typedef struct { const char *dict; const char *prop; CFStringRef ns; const char *prefix; const char *name; } f92propmap;
static const f92propmap f92propmaps[] = {
    {"{TIFF}", "Orientation", NULL, "tiff", "Orientation"},
    {"{TIFF}", "Make", NULL, "tiff", "Make"},
    {"{TIFF}", "Model", NULL, "tiff", "Model"},
    {"{TIFF}", "Software", NULL, "xmp", "CreatorTool"},
    {"{TIFF}", "Artist", NULL, "dc", "creator"},
    {"{TIFF}", "Copyright", NULL, "dc", "rights"},
    {"{TIFF}", "DateTime", NULL, "xmp", "ModifyDate"},
    {"{TIFF}", "ImageDescription", NULL, "dc", "description"},
    {"{TIFF}", "XResolution", NULL, "tiff", "XResolution"},
    {"{TIFF}", "YResolution", NULL, "tiff", "YResolution"},
    {"{TIFF}", "ResolutionUnit", NULL, "tiff", "ResolutionUnit"},
    {"{TIFF}", "HostComputer", NULL, "tiff", "HostComputer"},
    {"{TIFF}", "DocumentName", NULL, "tiff", "DocumentName"},
    {"{TIFF}", "Compression", NULL, "tiff", "Compression"},
    {"{TIFF}", "PhotometricInterpretation", NULL, "tiff", "PhotometricInterpretation"},
    {"{Exif}", "DateTimeOriginal", NULL, "photoshop", "DateCreated"},
    {"{Exif}", "DateTimeDigitized", NULL, "xmp", "CreateDate"},
    {"{Exif}", "ExposureTime", NULL, "exif", "ExposureTime"},
    {"{Exif}", "FNumber", NULL, "exif", "FNumber"},
    {"{Exif}", "FocalLength", NULL, "exif", "FocalLength"},
    {"{Exif}", "ISOSpeedRatings", NULL, "exif", "ISOSpeedRatings"},
    {"{Exif}", "ExifVersion", NULL, "exif", "ExifVersion"},
    {"{Exif}", "PixelXDimension", NULL, "exif", "PixelXDimension"},
    {"{Exif}", "PixelYDimension", NULL, "exif", "PixelYDimension"},
    {"{Exif}", "ColorSpace", NULL, "exif", "ColorSpace"},
    {"{Exif}", "Flash", NULL, "exif", "Flash"},
    {"{Exif}", "MeteringMode", NULL, "exif", "MeteringMode"},
    {"{Exif}", "ExposureProgram", NULL, "exif", "ExposureProgram"},
    {"{Exif}", "UserComment", NULL, "exif", "UserComment"},
    {"{Exif}", "RelatedSoundFile", NULL, "exif", "RelatedSoundFile"},
    {"{Exif}", "LensModel", NULL, "exifEX", "LensModel"},
    {"{Exif}", "LensMake", NULL, "exifEX", "LensMake"},
    {"{IPTC}", "Keywords", NULL, "dc", "subject"},
    {"{IPTC}", "Credit", NULL, "photoshop", "Credit"},
    {"{IPTC}", "Source", NULL, "photoshop", "Source"},
    {"{IPTC}", "Headline", NULL, "photoshop", "Headline"},
    {"{IPTC}", "ObjectName", NULL, "dc", "title"},
    {"{IPTC}", "Byline", NULL, "dc", "creator"},
    {"{IPTC}", "CopyrightNotice", NULL, "dc", "rights"},
    {"{IPTC}", "DateCreated", NULL, "photoshop", "DateCreated"},
    {"{IPTC}", "TimeCreated", NULL, "photoshop", "DateCreated"},
    {"{IPTC}", "City", NULL, "photoshop", "City"},
    {"{IPTC}", "Urgency", NULL, "photoshop", "Urgency"},
    {"{IPTC}", "Category", NULL, "photoshop", "Category"},
    {"{IPTC}", "SpecialInstructions", NULL, "photoshop", "Instructions"},
    {"{GPS}", "Latitude", NULL, "exif", "GPSLatitude"},
    {"{GPS}", "LatitudeRef", NULL, "exif", "GPSLatitudeRef"},
    {"{GPS}", "Longitude", NULL, "exif", "GPSLongitude"},
    {"{GPS}", "LongitudeRef", NULL, "exif", "GPSLongitudeRef"},
    {"{GPS}", "Altitude", NULL, "exif", "GPSAltitude"},
    {"{GPS}", "AltitudeRef", NULL, "exif", "GPSAltitudeRef"},
    {"{GPS}", "TimeStamp", NULL, "exif", "GPSTimeStamp"},
    {"{GPS}", "DateStamp", NULL, "exif", "GPSTimeStamp"},
    {"{GPS}", "Speed", NULL, "exif", "GPSSpeed"},
    {"{GPS}", "SpeedRef", NULL, "exif", "GPSSpeedRef"},
    {"{GPS}", "ImgDirection", NULL, "exif", "GPSImgDirection"},
    {"{GPS}", "ImgDirectionRef", NULL, "exif", "GPSImgDirectionRef"},
    {"{GPS}", "DestBearing", NULL, "exif", "GPSDestBearing"},
    {"{GPS}", "DestBearingRef", NULL, "exif", "GPSDestBearingRef"},
    {"{GPS}", "DestDistance", NULL, "exif", "GPSDestDistance"},
    {"{GPS}", "DestDistanceRef", NULL, "exif", "GPSDestDistanceRef"},
    {"{GPS}", "DestLatitude", NULL, "exif", "GPSDestLatitude"},
    {"{GPS}", "DestLatitudeRef", NULL, "exif", "GPSDestLatitudeRef"},
    {"{GPS}", "DestLongitude", NULL, "exif", "GPSDestLongitude"},
    {"{GPS}", "DestLongitudeRef", NULL, "exif", "GPSDestLongitudeRef"},
    {"{GPS}", "ProcessingMethod", NULL, "exif", "GPSProcessingMethod"},
    {"{GPS}", "AreaInformation", NULL, "exif", "GPSAreaInformation"},
    {"{GPS}", "MapDatum", NULL, "exif", "GPSMapDatum"},
    {"{GPS}", "MeasureMode", NULL, "exif", "GPSMeasureMode"},
    {"{GPS}", "Satellites", NULL, "exif", "GPSSatellites"},
    {"{GPS}", "Status", NULL, "exif", "GPSStatus"},
    {"{GPS}", "Track", NULL, "exif", "GPSTrack"},
    {"{GPS}", "TrackRef", NULL, "exif", "GPSTrackRef"},
    {"{GPS}", "DOP", NULL, "exif", "GPSDOP"},
    {"{GPS}", "Differential", NULL, "exif", "GPSDifferential"},
    {"{GPS}", "HPositioningError", NULL, "exif", "GPSHPositioningError"},
    {"{GPS}", "GPSVersion", NULL, "exif", "GPSVersionID"},
};
static const f92propmap *f92_lookupPropMap(CFStringRef dict, CFStringRef prop)
{
    if (!dict || !prop) return NULL;
    char db[128] = "", pb[256] = "";
    CFStringGetCString(dict, db, sizeof db, kCFStringEncodingUTF8);
    CFStringGetCString(prop, pb, sizeof pb, kCFStringEncodingUTF8);
    for (unsigned i = 0; i < sizeof f92propmaps / sizeof f92propmaps[0]; i++) {
        if (!strcmp(db, f92propmaps[i].dict) && !strcmp(pb, f92propmaps[i].prop)) return &f92propmaps[i];
    }
    return NULL;
}
static CFStringRef f92_mapNS(const f92propmap *m)
{
    if (m->ns) return m->ns;
    if (!strcmp(m->prefix, "tiff")) return kCGImageMetadataNamespaceTIFF;
    if (!strcmp(m->prefix, "exif")) return kCGImageMetadataNamespaceExif;
    if (!strcmp(m->prefix, "exifEX")) return kCGImageMetadataNamespaceExifEX;
    if (!strcmp(m->prefix, "dc")) return kCGImageMetadataNamespaceDublinCore;
    if (!strcmp(m->prefix, "photoshop")) return kCGImageMetadataNamespacePhotoshop;
    return kCGImageMetadataNamespaceXMPBasic;
}

CGImageMetadataTagRef CGImageMetadataCopyTagMatchingImageProperty(CGImageMetadataRef metadata, CFStringRef dictionaryName, CFStringRef propertyName)
{
    _F84Metadata *md = as_meta(metadata);
    if (!md) return NULL;
    const f92propmap *m = f92_lookupPropMap(dictionaryName, propertyName);
    if (!m) return NULL;
    CFStringRef nm = f84_cstr(m->name);
    _F84MetaTag *t = nm ? f92_findTopByNS(md, f92_mapNS(m), nm) : nil;
    if (nm) CFRelease(nm);
    if (!t) return NULL;
    _F84MetaTag *copy = f92_tagDeepCopy(t);
    return (CGImageMetadataTagRef)copy;
}

bool CGImageMetadataSetValueMatchingImageProperty(CGMutableImageMetadataRef metadata, CFStringRef dictionaryName, CFStringRef propertyName, CFTypeRef value)
{
    _F84Metadata *md = as_meta(metadata);
    if (!md) return false;
    const f92propmap *m = f92_lookupPropMap(dictionaryName, propertyName);
    if (!m) return false;
    CFStringRef ns = f92_mapNS(m);
    CFStringRef px = f84_cstr(m->prefix);
    CFStringRef nm = f84_cstr(m->name);
    _F84MetaTag *existing = nm ? f92_findTopByNS(md, ns, nm) : nil;
    CFStringRef sval = f92_isScalar(value) ? f92_stringifyScalar(value) : NULL;
    BOOL isArrVal = value && CFGetTypeID(value) == CFArrayGetTypeID();
    if (existing) {
        if (existing->_type == kCGImageMetadataTypeString && sval) {
            f92_tagSetValue(existing, sval);
        } else if (existing->_type == kCGImageMetadataTypeArrayOrdered && isArrVal) {
            CFArrayRef conv = f92_convertArray(ns, px, (CFArrayRef)value);
            f92_tagSetValue(existing, conv);
            if (conv) CFRelease(conv);
        } else {
            f92_tagSetValue(existing, NULL);
        }
    } else if (isArrVal) {
        CFArrayRef conv = f92_convertArray(ns, px, (CFArrayRef)value);
        _F84MetaTag *nt = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:kCGImageMetadataTypeArrayOrdered value:conv];
        if (conv) CFRelease(conv);
        if (nt) { [md->_tags addObject:nt]; [nt release]; }
    } else {
        _F84MetaTag *nt = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:kCGImageMetadataTypeString value:sval];
        if (nt) { [md->_tags addObject:nt]; [nt release]; }
    }
    if (sval) CFRelease(sval);
    if (px) CFRelease(px);
    if (nm) CFRelease(nm);
    return true;
}

/* ---------- XMP serialization ---------- */
static void f92_appendEscapedText(CFMutableStringRef out, CFStringRef s)
{
    char buf[4096];
    if (!s || !CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) {
        /* long strings: chunked */
        CFIndex total = s ? CFStringGetLength(s) : 0;
        for (CFIndex i = 0; i < total; i++) {
            UniChar ch = 0;
            CFStringGetCharacters(s, CFRangeMake(i, 1), &ch);
            if (ch == '&') CFStringAppend(out, CFSTR("&amp;"));
            else if (ch == '<') CFStringAppend(out, CFSTR("&lt;"));
            else if (ch == '>') CFStringAppend(out, CFSTR("&gt;"));
            else if (ch == '\n') CFStringAppend(out, CFSTR("&#xA;"));
            else if (ch == '\t') CFStringAppend(out, CFSTR("&#x9;"));
            else if (ch == '\r') CFStringAppend(out, CFSTR("&#xD;"));
            else { CFStringRef one = CFStringCreateWithCharacters(NULL, &ch, 1); if (one) { CFStringAppend(out, one); CFRelease(one); } }
        }
        return;
    }
    const char *run = buf;
    for (const char *p = buf; ; p++) {
        char c = *p;
        const char *esc = NULL;
        if (c == '&') esc = "&amp;";
        else if (c == '<') esc = "&lt;";
        else if (c == '>') esc = "&gt;";
        else if (c == '\n') esc = "&#xA;";
        else if (c == '\t') esc = "&#x9;";
        else if (c == '\r') esc = "&#xD;";
        if (esc || c == 0) {
            if (p > run) {
                CFStringRef cs = CFStringCreateWithBytes(NULL, (const UInt8 *)run, (CFIndex)(p - run), kCFStringEncodingUTF8, false);
                if (cs) { CFStringAppend(out, cs); CFRelease(cs); }
            }
            if (!esc) break;
            CFStringAppend(out, f84_cstr(esc));
            run = p + 1;
        }
    }
}
static void f92_appendEscapedAttr(CFMutableStringRef out, CFStringRef s)
{
    char buf[2048];
    if (!s || !CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8)) return;
    const char *run = buf;
    for (const char *p = buf; ; p++) {
        char c = *p;
        const char *esc = NULL;
        if (c == '&') esc = "&amp;";
        else if (c == '<') esc = "&lt;";
        else if (c == '>') esc = "&gt;";
        else if (c == '"') esc = "&quot;";
        else if (c == '\n') esc = "&#xA;";
        else if (c == '\t') esc = "&#x9;";
        else if (c == '\r') esc = "&#xD;";
        if (esc || c == 0) {
            if (p > run) {
                CFStringRef cs = CFStringCreateWithBytes(NULL, (const UInt8 *)run, (CFIndex)(p - run), kCFStringEncodingUTF8, false);
                if (cs) { CFStringAppend(out, cs); CFRelease(cs); }
            }
            if (!esc) break;
            CFStringAppend(out, f84_cstr(esc));
            run = p + 1;
        }
    }
}
static CFStringRef f92_tagTextValue(_F84MetaTag *tag)
{
    /* string form of a scalar tag value (new ref via stringify for scalars, retain for strings) */
    if (!tag || !tag->_value) return NULL;
    if (CFGetTypeID(tag->_value) == CFStringGetTypeID()) return (CFStringRef)CFRetain(tag->_value);
    if (f92_isScalar(tag->_value)) return f92_stringifyScalar(tag->_value);
    return NULL;
}
static CFStringRef f92_valueText(CFTypeRef v)
{
    if (!v) return NULL;
    if (CFGetTypeID(v) == CFStringGetTypeID()) return (CFStringRef)CFRetain(v);
    if (f92_isScalar(v)) return f92_stringifyScalar(v);
    return NULL;
}
static void f92_serializeElement(CFMutableStringRef out, _F84MetaTag *tag, CFStringRef exportPrefix, int indent, _F84Metadata *md);
static void f92_serializeLi(CFMutableStringRef out, CFTypeRef elem, _F84Metadata *md, BOOL isAlt)
{
    CFStringAppend(out, CFSTR("               <rdf:li"));
    CFStringRef lang = NULL;
    _F84MetaTag *et = (elem && CFGetTypeID(elem) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)elem) : nil;
    if (et && isAlt) {
        lang = f92_elemLangQual(et);
        if (lang) {
            CFStringAppend(out, CFSTR(" xml:lang=\""));
            f92_appendEscapedAttr(out, lang);
            CFStringAppend(out, CFSTR("\""));
        }
    }
    (void)md;
    if (et && et->_type == kCGImageMetadataTypeStructure && et->_value && CFGetTypeID(et->_value) == CFDictionaryGetTypeID()) {
        CFStringAppend(out, CFSTR(" rdf:parseType=\"Resource\">\n"));
        CFIndex nd = CFDictionaryGetCount((CFDictionaryRef)et->_value);
        if (nd > 0 && nd <= 512) {
            CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * nd);
            CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * nd);
            if (keys && vals) {
                CFDictionaryGetKeysAndValues((CFDictionaryRef)et->_value, (const void **)keys, (const void **)vals);
                for (CFIndex i = 0; i < nd; i++) {
                    _F84MetaTag *ft = (vals[i] && CFGetTypeID(vals[i]) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)vals[i]) : nil;
                    CFStringRef ftxt = ft ? f92_tagTextValue(ft) : f92_valueText(vals[i]);
                    char kb[512] = "";
                    CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
                    CFStringRef fpx = ft && ft->_prefix ? ft->_prefix : et->_prefix;
                    char pb[128] = "";
                    if (fpx) CFStringGetCString(fpx, pb, sizeof pb, kCFStringEncodingUTF8);
                    { char hb[700]; snprintf(hb, sizeof hb, "                  <%s:%s", pb, kb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }

                    if (ftxt && CFStringGetLength(ftxt) > 0) {
                        CFStringAppend(out, CFSTR(">"));
                        f92_appendEscapedText(out, ftxt);
                        char cb[600]; snprintf(cb, sizeof cb, "</%s:%s>\n", pb, kb);
                        CFStringRef cbs = f84_cstr(cb); if (cbs) { CFStringAppend(out, cbs); CFRelease(cbs); }
                    } else {
                        CFStringAppend(out, CFSTR("/>\n"));
                    }
                    if (ftxt) CFRelease(ftxt);
                }
            }
            free(keys); free(vals);
        }
        CFStringAppend(out, CFSTR("               </rdf:li>\n"));
        return;
    }
    CFStringRef txt = et ? f92_tagTextValue(et) : f92_valueText(elem);
    if (txt && CFStringGetLength(txt) > 0) {
        CFStringAppend(out, CFSTR(">"));
        f92_appendEscapedText(out, txt);
        CFStringAppend(out, CFSTR("</rdf:li>\n"));
    } else {
        CFStringAppend(out, CFSTR("/>\n"));
    }
    if (txt) CFRelease(txt);
}
static void f92_serializeElement(CFMutableStringRef out, _F84MetaTag *tag, CFStringRef exportPrefix, int indent, _F84Metadata *md)
{
    (void)indent; (void)md;
    char pb[256] = "";
    if (exportPrefix) CFStringGetCString(exportPrefix, pb, sizeof pb, kCFStringEncodingUTF8);
    char nb[512] = "";
    if (tag->_name) CFStringGetCString(tag->_name, nb, sizeof nb, kCFStringEncodingUTF8);
    { char hb[900]; snprintf(hb, sizeof hb, "         <%s:%s", pb, nb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }

    if (tag->_type == kCGImageMetadataTypeStructure) {
        if (tag->_value && CFGetTypeID(tag->_value) == CFDictionaryGetTypeID()) {
            CFIndex nd = CFDictionaryGetCount((CFDictionaryRef)tag->_value);
            if (nd == 0) {
                CFStringAppend(out, CFSTR(" rdf:parseType=\"Resource\"/>\n"));
                return;
            }
            CFStringAppend(out, CFSTR(" rdf:parseType=\"Resource\">\n"));
            CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * (nd <= 512 ? nd : 1));
            CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * (nd <= 512 ? nd : 1));
            if (keys && vals && nd <= 512) {
                CFDictionaryGetKeysAndValues((CFDictionaryRef)tag->_value, (const void **)keys, (const void **)vals);
                for (CFIndex i = 0; i < nd; i++) {
                    _F84MetaTag *ft = (vals[i] && CFGetTypeID(vals[i]) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)vals[i]) : nil;
                    CFStringRef ftxt = ft ? f92_tagTextValue(ft) : f92_valueText(vals[i]);
                    char kb[512] = "", fb[128] = "";
                    CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
                    CFStringRef fpx = ft && ft->_prefix ? ft->_prefix : tag->_prefix;
                    /* export prefix for the field's namespace */
                    CFStringRef fexp = fpx;
                    if (ft && ft->_ns) {
                        CFStringRef rp = md ? f92_registryPrefixForNS(md, ft->_ns) : NULL;
                        if (rp) fexp = rp;
                    }
                    if (fexp) CFStringGetCString(fexp, fb, sizeof fb, kCFStringEncodingUTF8);
                    if (ftxt && CFStringGetLength(ftxt) > 0) {
                        { char hb[700]; snprintf(hb, sizeof hb, "            <%s:%s>", fb, kb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
                        f92_appendEscapedText(out, ftxt);
                        char cb[700]; snprintf(cb, sizeof cb, "</%s:%s>\n", fb, kb);
                        CFStringRef cbs = f84_cstr(cb); if (cbs) { CFStringAppend(out, cbs); CFRelease(cbs); }
                    } else {
                        { char hb[700]; snprintf(hb, sizeof hb, "            <%s:%s/>\n", fb, kb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
                    }
                    if (ftxt) CFRelease(ftxt);
                }
            }
            free(keys); free(vals);
            { char hb[900]; snprintf(hb, sizeof hb, "         </%s:%s>\n", pb, nb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
            return;
        }
        CFStringAppend(out, CFSTR(" rdf:parseType=\"Resource\"/>\n"));
        return;
    }
    if (f92_isArrayType(tag->_type) || tag->_type == kCGImageMetadataTypeAlternateText || tag->_type == kCGImageMetadataTypeAlternateArray) {
        const char *container = (tag->_type == kCGImageMetadataTypeArrayUnordered) ? "Bag" : (tag->_type == kCGImageMetadataTypeArrayOrdered) ? "Seq" : "Alt";
        BOOL isAlt = (tag->_type == kCGImageMetadataTypeAlternateText || tag->_type == kCGImageMetadataTypeAlternateArray);
        BOOL hasArray = tag->_value && CFGetTypeID(tag->_value) == CFArrayGetTypeID();
        CFIndex count = hasArray ? CFArrayGetCount((CFArrayRef)tag->_value) : 0;
        CFStringAppend(out, CFSTR(">\n"));
        if (count == 0) {
            { char hb[128]; snprintf(hb, sizeof hb, "            <rdf:%s/>\n", container); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
        } else {
            { char hb[128]; snprintf(hb, sizeof hb, "            <rdf:%s>\n", container); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
            for (CFIndex i = 0; i < count; i++) f92_serializeLi(out, CFArrayGetValueAtIndex((CFArrayRef)tag->_value, i), md, isAlt);
            { char hb[128]; snprintf(hb, sizeof hb, "            </rdf:%s>\n", container); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
        }
        { char hb[900]; snprintf(hb, sizeof hb, "         </%s:%s>\n", pb, nb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
        return;
    }
    /* scalar (default/string/unknown): text when type is string, else also text */
    CFStringRef txt = f92_tagTextValue(tag);
    if (txt && CFStringGetLength(txt) > 0) {
        CFStringAppend(out, CFSTR(">"));
        f92_appendEscapedText(out, txt);
        { char hb[900]; snprintf(hb, sizeof hb, "</%s:%s>\n", pb, nb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
    } else {
        CFStringAppend(out, CFSTR("/>\n"));
    }
    if (txt) CFRelease(txt);
}
static BOOL f92_altNeedsEmptyData(_F84MetaTag *tag)
{
    if (!tag || tag->_type != kCGImageMetadataTypeAlternateText) return NO;
    if (!tag->_value || CFGetTypeID(tag->_value) != CFArrayGetTypeID()) return NO;
    CFIndex n = CFArrayGetCount((CFArrayRef)tag->_value);
    for (CFIndex i = 0; i < n; i++) {
        CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)tag->_value, i);
        _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
        if (et && !f92_elemLangQual(et)) return YES;
        if (!et) return YES;
    }
    return NO;
}

CFDataRef CGImageMetadataCreateXMPData(CGImageMetadataRef metadata, CFDictionaryRef options)
{
    (void)options;
    _F84Metadata *md = as_meta(metadata);
    if (!md) return NULL;
    if ([md->_tags count] == 0) return NULL;
    NSMutableArray *serializable = [NSMutableArray array];
    for (_F84MetaTag *t in md->_tags) {
        if (t->_ns && f92_streq(t->_ns, kF92NSIIO)) continue;
        [serializable addObject:t];
    }
    for (_F84MetaTag *t in serializable) {
        if (f92_altNeedsEmptyData(t)) {
            return CFDataCreate(NULL, (const UInt8 *)"", 0);
        }
    }
    /* distinct namespaces in first-appearance order, with export prefixes */
    NSMutableArray *nsOrder = [NSMutableArray array];
    NSMutableDictionary *exportForNS = [NSMutableDictionary dictionary];
    NSMutableSet *usedPrefixes = [NSMutableSet set];
    for (_F84MetaTag *t in serializable) {
        CFStringRef ns = t->_ns ? t->_ns : (CFStringRef)@"";
        BOOL seen = NO;
        for (id existing in nsOrder) if (f92_streq((CFStringRef)existing, ns)) { seen = YES; break; }
        if (seen) continue;
        [nsOrder addObject:(id)ns];
        CFStringRef cand = f92_registryPrefixForNS(md, ns);
        if (!cand) cand = t->_prefix;
        if (!cand) cand = (CFStringRef)@"";
        NSString *candStr = (NSString *)cand;
        if ([usedPrefixes containsObject:candStr]) {
            int serial = 1;
            NSString *ncand;
            do {
                ncand = [NSString stringWithFormat:@"%@_%d_", candStr, serial++];
            } while ([usedPrefixes containsObject:ncand]);
            candStr = ncand;
        }
        [usedPrefixes addObject:candStr];
        [exportForNS setObject:candStr forKey:(id)ns];
    }
    CFMutableStringRef out = CFStringCreateMutable(NULL, 0);
    CFStringAppend(out, CFSTR("<x:xmpmeta xmlns:x=\"adobe:ns:meta/\" x:xmptk=\"XMP Core 6.0.0\">\n"));
    CFStringAppend(out, CFSTR("   <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"));
    if ([serializable count] == 0) {
        CFStringAppend(out, CFSTR("      <rdf:Description rdf:about=\"\"/>\n"));
    } else {
        CFStringAppend(out, CFSTR("      <rdf:Description rdf:about=\"\"\n"));
        for (id nsObj in nsOrder) {
            CFStringRef ns = (CFStringRef)nsObj;
            CFStringRef px = (CFStringRef)[exportForNS objectForKey:nsObj];
            char pb[256] = "";
            if (px) CFStringGetCString(px, pb, sizeof pb, kCFStringEncodingUTF8);
            { char hb[400]; snprintf(hb, sizeof hb, "            xmlns:%s=\"", pb); CFStringRef hbs = f84_cstr(hb); if (hbs) { CFStringAppend(out, hbs); CFRelease(hbs); } }
            f92_appendEscapedAttr(out, ns);
            CFStringAppend(out, CFSTR("\""));
            if (nsObj == [nsOrder lastObject]) CFStringAppend(out, CFSTR(">\n"));
            else CFStringAppend(out, CFSTR("\n"));
        }
        /* elements grouped by namespace in ns order */
        for (id nsObj in nsOrder) {
            CFStringRef ns = (CFStringRef)nsObj;
            CFStringRef px = (CFStringRef)[exportForNS objectForKey:nsObj];
            for (_F84MetaTag *t in serializable) {
                CFStringRef tns = t->_ns ? t->_ns : (CFStringRef)@"";
                if (!f92_streq(tns, ns)) continue;
                f92_serializeElement(out, t, px, 9, md);
            }
        }
        CFStringAppend(out, CFSTR("      </rdf:Description>\n"));
    }
    CFStringAppend(out, CFSTR("   </rdf:RDF>\n"));
    CFStringAppend(out, CFSTR("</x:xmpmeta>\n"));
    CFDataRef data = CFStringCreateExternalRepresentation(NULL, out, kCFStringEncodingUTF8, 0);
    CFRelease(out);
    return data;
}

/* ---------- XMP parsing ---------- */
typedef struct f92xnode f92xnode;
typedef struct { char *qname; char *value; } f92xattr;
struct f92xnode {
    char *qname;
    f92xattr *attrs; int nattrs, capAttrs;
    f92xnode **kids; int nkids, capKids;
    CFMutableStringRef text;
};
static void f92_xnodeAddAttr(f92xnode *n, const char *qn, const char *val);
static f92xnode *f92_xnodeNew(const char *qn)
{
    f92xnode *n = (f92xnode *)calloc(1, sizeof(f92xnode));
    if (n) { n->qname = strdup(qn); n->text = CFStringCreateMutable(NULL, 0); }
    return n;
}
static void f92_xnodeFree(f92xnode *n)
{
    if (!n) return;
    free(n->qname);
    for (int i = 0; i < n->nattrs; i++) { free(n->attrs[i].qname); free(n->attrs[i].value); }
    free(n->attrs);
    for (int i = 0; i < n->nkids; i++) f92_xnodeFree(n->kids[i]);
    free(n->kids);
    if (n->text) CFRelease(n->text);
    free(n);
}
static void f92_xnodeAddAttr(f92xnode *n, const char *qn, const char *val)
{
    if (n->nattrs >= n->capAttrs) {
        n->capAttrs = n->capAttrs ? n->capAttrs * 2 : 8;
        n->attrs = (f92xattr *)realloc(n->attrs, sizeof(f92xattr) * n->capAttrs);
    }
    n->attrs[n->nattrs].qname = strdup(qn);
    n->attrs[n->nattrs].value = strdup(val);
    n->nattrs++;
}
static void f92_xnodeAddKid(f92xnode *n, f92xnode *kid)
{
    if (n->nkids >= n->capKids) {
        n->capKids = n->capKids ? n->capKids * 2 : 8;
        n->kids = (f92xnode **)realloc(n->kids, sizeof(f92xnode *) * n->capKids);
    }
    n->kids[n->nkids++] = kid;
}
static const char *f92_xattr(f92xnode *n, const char *qn)
{
    for (int i = 0; i < n->nattrs; i++) if (!strcmp(n->attrs[i].qname, qn)) return n->attrs[i].value;
    return NULL;
}
static void f92_xsplitQName(const char *qn, char *prefix, size_t pcap, char *local, size_t lcap)
{
    const char *colon = strchr(qn, ':');
    if (colon) {
        snprintf(prefix, pcap, "%.*s", (int)(colon - qn), qn);
        snprintf(local, lcap, "%s", colon + 1);
    } else {
        prefix[0] = 0;
        snprintf(local, lcap, "%s", qn);
    }
}
static void f92_appendDecoded(CFMutableStringRef out, const char *s, size_t len)
{
    size_t i = 0;
    while (i < len) {
        if (s[i] == '&') {
            const char *semi = memchr(s + i, ';', len - i < 16 ? len - i : 16);
            if (semi) {
                char ent[16];
                size_t elen = (size_t)(semi - (s + i + 1));
                if (elen < sizeof ent) {
                    memcpy(ent, s + i + 1, elen); ent[elen] = 0;
                    if (!strcmp(ent, "lt")) { CFStringAppend(out, CFSTR("<")); i = (size_t)(semi - s) + 1; continue; }
                    if (!strcmp(ent, "gt")) { CFStringAppend(out, CFSTR(">")); i = (size_t)(semi - s) + 1; continue; }
                    if (!strcmp(ent, "amp")) { CFStringAppend(out, CFSTR("&")); i = (size_t)(semi - s) + 1; continue; }
                    if (!strcmp(ent, "quot")) { CFStringAppend(out, CFSTR("\"")); i = (size_t)(semi - s) + 1; continue; }
                    if (!strcmp(ent, "apos")) { CFStringAppend(out, CFSTR("'")); i = (size_t)(semi - s) + 1; continue; }
                    if (ent[0] == '#') {
                        long cp;
                        if (ent[1] == 'x' || ent[1] == 'X') cp = strtol(ent + 2, NULL, 16);
                        else cp = strtol(ent + 1, NULL, 10);
                        if (cp > 0 && cp < 0x110000) {
                            CFStringRef one = NULL;
                            UniChar uch = (UniChar)cp;
                            if (cp <= 0xFFFF) one = CFStringCreateWithCharacters(NULL, &uch, 1);
                            else {
                                UniChar pair[2];
                                long v = cp - 0x10000;
                                pair[0] = (UniChar)(0xD800 + (v >> 10));
                                pair[1] = (UniChar)(0xDC00 + (v & 0x3FF));
                                one = CFStringCreateWithCharacters(NULL, pair, 2);
                            }
                            if (one) { CFStringAppend(out, one); CFRelease(one); }
                            i = (size_t)(semi - s) + 1;
                            continue;
                        }
                    }
                }
            }
            CFStringAppend(out, CFSTR("&"));
            i++;
            continue;
        }
        /* copy one UTF-8 sequence */
        size_t need = 1;
        unsigned char c0 = (unsigned char)s[i];
        if (c0 >= 0xF0) need = 4; else if (c0 >= 0xE0) need = 3; else if (c0 >= 0xC0) need = 2;
        if (i + need > len) need = 1;
        CFStringRef chunk = CFStringCreateWithBytes(NULL, (const UInt8 *)s + i, need, kCFStringEncodingUTF8, false);
        if (chunk) { CFStringAppend(out, chunk); CFRelease(chunk); }
        i += need;
    }
}
static CFStringRef f92_decodedAttr(const char *s)
{
    CFMutableStringRef out = CFStringCreateMutable(NULL, 0);
    f92_appendDecoded(out, s, strlen(s));
    return out;
}
typedef struct { const char *p; const char *end; BOOL failed; } f92xparse;
static void f92_xskipWs(f92xparse *x)
{
    while (x->p < x->end && (*x->p == ' ' || *x->p == '\t' || *x->p == '\n' || *x->p == '\r')) x->p++;
}
static f92xnode *f92_xparseElem(f92xparse *x);
static f92xnode *f92_xparseElem(f92xparse *x)
{
    if (x->p >= x->end || *x->p != '<') { x->failed = YES; return NULL; }
    x->p++;
    if (x->p >= x->end || *x->p == '/' || *x->p == '?' || *x->p == '!') { x->failed = YES; return NULL; }
    const char *ns = x->p;
    while (x->p < x->end && *x->p != ' ' && *x->p != '\t' && *x->p != '\n' && *x->p != '\r' && *x->p != '>' && *x->p != '/') x->p++;
    char *qn = f92_dupRange(ns, (size_t)(x->p - ns));
    f92xnode *node = f92_xnodeNew(qn);
    free(qn);
    if (!node) { x->failed = YES; return NULL; }
    BOOL selfClose = NO;
    while (YES) {
        f92_xskipWs(x);
        if (x->p >= x->end) { x->failed = YES; break; }
        if (*x->p == '/') {
            x->p++;
            if (x->p < x->end && *x->p == '>') { x->p++; selfClose = YES; break; }
            x->failed = YES; break;
        }
        if (*x->p == '>') { x->p++; break; }
        const char *as = x->p;
        while (x->p < x->end && *x->p != '=' && *x->p != ' ' && *x->p != '\t' && *x->p != '\n' && *x->p != '\r' && *x->p != '>' && *x->p != '/') x->p++;
        char *aqn = f92_dupRange(as, (size_t)(x->p - as));
        f92_xskipWs(x);
        if (x->p >= x->end || *x->p != '=') { free(aqn); x->failed = YES; break; }
        x->p++;
        f92_xskipWs(x);
        if (x->p >= x->end || (*x->p != '"' && *x->p != '\'')) { free(aqn); x->failed = YES; break; }
        char quote = *x->p++;
        const char *vs = x->p;
        while (x->p < x->end && *x->p != quote) x->p++;
        if (x->p >= x->end) { free(aqn); x->failed = YES; break; }
        char *raw = f92_dupRange(vs, (size_t)(x->p - vs));
        x->p++;
        CFStringRef dec = raw ? f92_decodedAttr(raw) : NULL;
        char vbuf[8192];
        if (dec) CFStringGetCString(dec, vbuf, sizeof vbuf, kCFStringEncodingUTF8); else vbuf[0] = 0;
        f92_xnodeAddAttr(node, aqn, vbuf);
        if (dec) CFRelease(dec);
        free(raw); free(aqn);
    }
    if (x->failed || selfClose) return node;
    while (YES) {
        if (x->p >= x->end) { x->failed = YES; break; }
        if (*x->p == '<') {
            if (x->p + 1 < x->end && x->p[1] == '/') {
                x->p += 2;
                const char *cs = x->p;
                while (x->p < x->end && *x->p != '>') x->p++;
                if (x->p >= x->end) { x->failed = YES; break; }
                char *closeName = f92_dupRange(cs, (size_t)(x->p - cs));
                x->p++;
                if (strcmp(closeName, node->qname) != 0) { free(closeName); x->failed = YES; break; }
                free(closeName);
                break;
            } else if (x->p + 3 < x->end && !memcmp(x->p, "<!--", 4)) {
                const char *ce = strstr(x->p + 4, "-->");
                if (!ce) { x->failed = YES; break; }
                x->p = ce + 3;
            } else if (x->p + 8 < x->end && !memcmp(x->p, "<![CDATA[", 9)) {
                const char *cs = x->p + 9;
                const char *ce = strstr(cs, "]]>");
                if (!ce) { x->failed = YES; break; }
                f92_appendDecoded(node->text, cs, (size_t)(ce - cs));
                x->p = ce + 3;
            } else if (x->p + 1 < x->end && x->p[1] == '?') {
                const char *ce = strstr(x->p + 2, "?>");
                if (!ce) { x->failed = YES; break; }
                x->p = ce + 2;
            } else {
                f92xnode *kid = f92_xparseElem(x);
                if (x->failed || !kid) { if (kid) f92_xnodeFree(kid); break; }
                f92_xnodeAddKid(node, kid);
            }
        } else {
            const char *ts = x->p;
            while (x->p < x->end && *x->p != '<') x->p++;
            f92_appendDecoded(node->text, ts, (size_t)(x->p - ts));
        }
    }
    return node;
}
/* namespace scope: list of (prefix, uri) collected from ancestors */
typedef struct { char *prefix; char *uri; } f92nsent;
typedef struct { f92nsent *ents; int n, cap; } f92nsscope;
static void f92_nsPush(f92nsscope *sc, f92xnode *node)
{
    for (int i = 0; i < node->nattrs; i++) {
        const char *qn = node->attrs[i].qname;
        const char *uri = NULL; const char *prefix = NULL;
        if (!strcmp(qn, "xmlns")) { prefix = ""; uri = node->attrs[i].value; }
        else if (!strncmp(qn, "xmlns:", 6)) { prefix = qn + 6; uri = node->attrs[i].value; }
        else continue;
        if (sc->n >= sc->cap) { sc->cap = sc->cap ? sc->cap * 2 : 16; sc->ents = (f92nsent *)realloc(sc->ents, sizeof(f92nsent) * sc->cap); }
        sc->ents[sc->n].prefix = strdup(prefix);
        sc->ents[sc->n].uri = strdup(uri);
        sc->n++;
    }
}
static void f92_nsPop(f92nsscope *sc, int saved)
{
    while (sc->n > saved) { sc->n--; free(sc->ents[sc->n].prefix); free(sc->ents[sc->n].uri); }
}
static const char *f92_nsLookup(f92nsscope *sc, const char *prefix)
{
    for (int i = sc->n - 1; i >= 0; i--) if (!strcmp(sc->ents[i].prefix, prefix)) return sc->ents[i].uri;
    return NULL;
}
static _F84MetaTag *f92_tagFromNode(f92xnode *node, f92nsscope *sc, BOOL *failed);
static _F84MetaTag *f92_tagFromNode(f92xnode *node, f92nsscope *sc, BOOL *failed)
{
    char prefix[256], local[512];
    f92_xsplitQName(node->qname, prefix, sizeof prefix, local, sizeof local);
    const char *uri = f92_nsLookup(sc, prefix);
    if (!uri) { *failed = YES; return nil; }
    CFStringRef ns = f84_cstr(uri);
    CFStringRef px = f84_cstr(prefix);
    CFStringRef nm = f84_cstr(local);
    const char *parseType = f92_xattr(node, "rdf:parseType");
    /* container element? */
    f92xnode *onlyKid = (node->nkids == 1) ? node->kids[0] : NULL;
    char kp[256] = "", kl[512] = "";
    if (onlyKid) f92_xsplitQName(onlyKid->qname, kp, sizeof kp, kl, sizeof kl);
    BOOL isArrayKid = onlyKid && (!strcmp(kl, "Seq") || !strcmp(kl, "Bag") || !strcmp(kl, "Alt"));
    BOOL isStruct = (parseType && !strcmp(parseType, "Resource")) || (onlyKid && !strcmp(kl, "Description")) || (node->nkids > 0 && !isArrayKid);
    _F84MetaTag *tag = nil;
    if (isArrayKid) {
        int atype = !strcmp(kl, "Alt") ? (int)kCGImageMetadataTypeAlternateText : (int)kCGImageMetadataTypeArrayUnordered;
        int saved = sc->n;
        f92_nsPush(sc, onlyKid);
        int kidBase = sc->n;
        CFMutableArrayRef elems = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < onlyKid->nkids; i++) {
            f92xnode *li = onlyKid->kids[i];
            char lp[64], ll[128];
            f92_xsplitQName(li->qname, lp, sizeof lp, ll, sizeof ll);
            if (strcmp(ll, "li") != 0) continue;
            f92_nsPush(sc, li);
            char enm[32]; snprintf(enm, sizeof enm, "[%d]", i);
            CFStringRef enms = f84_cstr(enm);
            CFStringRef kval = CFStringCreateCopy(NULL, li->text);
            NSMutableArray *quals = nil;
            const char *lang = f92_xattr(li, "xml:lang");
            if (lang) {
                CFStringRef lv = f84_cstr(lang);
                _F84MetaTag *lq = [[_F84MetaTag alloc] initWithNS:kF92NSXML prefix:(CFStringRef)@"xml" name:(CFStringRef)@"lang" type:kCGImageMetadataTypeString value:lv];
                if (lv) CFRelease(lv);
                quals = [NSMutableArray array];
                if (lq) { [quals addObject:lq]; [lq release]; }
            }
            _F84MetaTag *elem = nil;
            if (li->nkids > 0 || (f92_xattr(li, "rdf:parseType") && !strcmp(f92_xattr(li, "rdf:parseType"), "Resource"))) {
                elem = f92_tagFromNode(li, sc, failed);
                if (elem) {
                    /* li-as-struct: rename to [i] */
                    CFStringRef rn = f84_cstr(enm);
                    if (rn) { f92_tagSetName(elem, rn); CFRelease(rn); }
                    if (quals && !elem->_quals) elem->_quals = [[NSMutableArray alloc] initWithArray:quals];
                }
            } else {
                elem = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:enms type:kCGImageMetadataTypeString value:kval quals:quals];
            }
            if (kval) CFRelease(kval);
            if (enms) CFRelease(enms);
            if (elem) { CFArrayAppendValue(elems, elem); [elem release]; }
            f92_nsPop(sc, kidBase);
        }
        f92_nsPop(sc, saved);
        tag = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:atype value:elems];
        CFRelease(elems);
    } else if (isStruct) {
        CFMutableDictionaryRef fields = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        f92xnode *descNode = node;
        int saved = sc->n;
        f92_nsPush(sc, node);
        if (onlyKid && !strcmp(kl, "Description")) {
            descNode = onlyKid;
            f92_nsPush(sc, onlyKid);
        }
        /* attributes of the Description become scalar fields */
        for (int i = 0; i < descNode->nattrs; i++) {
            const char *aqn = descNode->attrs[i].qname;
            if (!strncmp(aqn, "xmlns", 5) || !strcmp(aqn, "rdf:about") || !strcmp(aqn, "rdf:parseType")) continue;
            char ap[256], al[512];
            f92_xsplitQName(aqn, ap, sizeof ap, al, sizeof al);
            if (!ap[0]) continue;
            const char *auri = f92_nsLookup(sc, ap);
            if (!auri) { *failed = YES; break; }
            if (descNode->attrs[i].value[0] == 0) continue;
            CFStringRef av = f84_cstr(descNode->attrs[i].value);
            CFStringRef ans = f84_cstr(auri);
            CFStringRef apx = f84_cstr(ap);
            CFStringRef anm = f84_cstr(al);
            _F84MetaTag *ft = [[_F84MetaTag alloc] initWithNS:ans prefix:apx name:anm type:kCGImageMetadataTypeString value:av];
            if (av) CFRelease(av); if (ans) CFRelease(ans); if (apx) CFRelease(apx);
            if (ft) { if (anm) CFDictionarySetValue(fields, anm, ft); [ft release]; }
            if (anm) CFRelease(anm);
        }
        for (int i = 0; !*failed && i < descNode->nkids; i++) {
            _F84MetaTag *ft = f92_tagFromNode(descNode->kids[i], sc, failed);
            if (ft) {
                if (ft->_name) CFDictionarySetValue(fields, ft->_name, ft);
                [ft release];
            }
        }
        f92_nsPop(sc, saved);
        tag = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:kCGImageMetadataTypeStructure value:fields];
        CFRelease(fields);
    } else {
        if (CFStringGetLength(node->text) == 0) {
            /* host parser drops empty-valued properties */
            if (ns) CFRelease(ns);
            if (px) CFRelease(px);
            if (nm) CFRelease(nm);
            return nil;
        }
        CFStringRef kval = CFStringCreateCopy(NULL, node->text);
        tag = [[_F84MetaTag alloc] initWithNS:ns prefix:px name:nm type:kCGImageMetadataTypeString value:kval];
        if (kval) CFRelease(kval);
    }
    if (ns) CFRelease(ns);
    if (px) CFRelease(px);
    if (nm) CFRelease(nm);
    return tag;
}

CGImageMetadataRef CGImageMetadataCreateFromXMPData(CFDataRef data)
{
    return _iio_xmp_create_metadata_from_data(data);
}

/* ---------- enumeration ---------- */
static void f92_enumChildren(_F84MetaTag *tag, CFStringRef parentPath, BOOL recursive, CGImageMetadataTagBlock block, BOOL *stop);
static void f92_enumTag(_F84MetaTag *tag, CFStringRef path, BOOL recursive, CGImageMetadataTagBlock block, BOOL *stop)
{
    if (*stop || !block) return;
    BOOL keep = block(path, (CGImageMetadataTagRef)tag);
    if (!keep) { *stop = YES; return; }
    if (recursive) f92_enumChildren(tag, path, recursive, block, stop);
}
static void f92_enumChildren(_F84MetaTag *tag, CFStringRef parentPath, BOOL recursive, CGImageMetadataTagBlock block, BOOL *stop)
{
    if (!tag || *stop) return;
    char pp[1024] = "";
    if (parentPath) CFStringGetCString(parentPath, pp, sizeof pp, kCFStringEncodingUTF8);
    if (tag->_type == kCGImageMetadataTypeStructure && tag->_value && CFGetTypeID(tag->_value) == CFDictionaryGetTypeID()) {
        CFIndex n = CFDictionaryGetCount((CFDictionaryRef)tag->_value);
        if (n > 0 && n <= 512) {
            CFStringRef *keys = (CFStringRef *)malloc(sizeof(CFStringRef) * n);
            CFTypeRef *vals = (CFTypeRef *)malloc(sizeof(CFTypeRef) * n);
            if (keys && vals) {
                CFDictionaryGetKeysAndValues((CFDictionaryRef)tag->_value, (const void **)keys, (const void **)vals);
                for (CFIndex i = 0; i < n && !*stop; i++) {
                    _F84MetaTag *ft = (vals[i] && CFGetTypeID(vals[i]) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)vals[i]) : nil;
                    if (!ft) continue;
                    char kb[512] = "";
                    CFStringGetCString(keys[i], kb, sizeof kb, kCFStringEncodingUTF8);
                    char childPath[1200];
                    snprintf(childPath, sizeof childPath, "%s.%s", pp, kb);
                    CFStringRef cps = f84_cstr(childPath);
                    f92_enumTag(ft, cps, recursive, block, stop);
                    if (cps) CFRelease(cps);
                }
            }
            free(keys); free(vals);
        }
    } else if ((f92_isArrayType(tag->_type) || tag->_type == kCGImageMetadataTypeAlternateText) && tag->_value && CFGetTypeID(tag->_value) == CFArrayGetTypeID()) {
        CFIndex n = CFArrayGetCount((CFArrayRef)tag->_value);
        for (CFIndex i = 0; i < n && !*stop; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex((CFArrayRef)tag->_value, i);
            _F84MetaTag *et = (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) ? as_tag((CGImageMetadataTagRef)e) : nil;
            if (!et) continue;
            char childPath[1200];
            char nb[256] = "";
            if (et->_name) CFStringGetCString(et->_name, nb, sizeof nb, kCFStringEncodingUTF8);
            if (nb[0] == '[') snprintf(childPath, sizeof childPath, "%s%s", pp, nb);
            else snprintf(childPath, sizeof childPath, "%s[%ld]", pp, (long)i);
            CFStringRef cps = f84_cstr(childPath);
            f92_enumTag(et, cps, recursive, block, stop);
            if (cps) CFRelease(cps);
        }
    }
}

void CGImageMetadataEnumerateTagsUsingBlock(CGImageMetadataRef metadata, CFStringRef rootPath, CFDictionaryRef options, CGImageMetadataTagBlock block)
{
    _F84Metadata *md = as_meta(metadata);
    if (!md || !block) return;
    BOOL recursive = NO;
    if (options) {
        CFBooleanRef rv = (CFBooleanRef)CFDictionaryGetValue(options, kCGImageMetadataEnumerateRecursively);
        if (rv && CFBooleanGetValue(rv)) recursive = YES;
    }
    BOOL stop = NO;
    if (!rootPath || CFStringGetLength(rootPath) == 0) {
        for (_F84MetaTag *t in md->_tags) {
            if (stop) break;
            char pb[128] = "", nb[256] = "", path[512];
            if (t->_prefix) CFStringGetCString(t->_prefix, pb, sizeof pb, kCFStringEncodingUTF8);
            if (t->_name) CFStringGetCString(t->_name, nb, sizeof nb, kCFStringEncodingUTF8);
            snprintf(path, sizeof path, "%s:%s", pb, nb);
            CFStringRef ps = f84_cstr(path);
            f92_enumTag(t, ps, recursive, block, &stop);
            if (ps) CFRelease(ps);
        }
        return;
    }
    f92comp comps[F92_MAXCOMP]; int n = 0;
    if (!f92_parsePath(rootPath, comps, &n, NO)) return;
    _F84MetaTag *root = f92_walk(md, nil, comps, n);
    f92_freeComps(comps, n);
    if (!root) return;
    CFStringRef rp = (CFStringRef)CFRetain(rootPath);
    f92_enumChildren(root, rp, recursive, block, &stop);
    CFRelease(rp);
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
            CFStringRef key = CFStringCreateWithCString(NULL, rats[i].key, kCFStringEncodingUTF8);
            CFNumberRef n = key ? (CFNumberRef)CFDictionaryGetValue(exifd, key) : NULL;
            if (key) CFRelease(key);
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
