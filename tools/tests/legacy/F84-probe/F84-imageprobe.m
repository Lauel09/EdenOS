/* SPDX-License-Identifier: MPL-2.0 */
/* F84 ImageIO breadth probe: JPEG encode/decode facts, incremental sources,
   thumbnails, property dictionaries, multi-image sources, destination
   metadata/error paths, data-provider edge cases and the 16-bit retest.
   Same source on host Mac and guest; every output line starts with "F84 ". */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#include "F80-fixtures.h"
#include "F80-extra-fixtures.h"
#include "F84-fixtures.h"

extern const CFStringRef kCGImageSourceCreateThumbnailFromImageAlways;
extern const CFStringRef kCGImageSourceCreateThumbnailFromImageIfAbsent;
extern const CFStringRef kCGImageSourceThumbnailMaxPixelSize;
extern const CFStringRef kCGImageSourceCreateThumbnailWithTransform;

#define RUN_CASE(label, ...) do { \
    emit("F84 MARK %s", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("F84 CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

/* ---- output ---- */
static void emit(const char *fmt, ...)
{
    char buf[4096]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s\n", buf); fflush(stdout);
}

/* ---- SHA-256 ---- */
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t buflen; } sha256_ctx;
static const uint32_t k256[64] = {
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x,n) (((x)>>(n))|((x)<<(32-(n))))
static void sha256_block(sha256_ctx *c, const unsigned char *p)
{
    uint32_t w[64]; int i;
    for (i = 0; i < 16; i++) w[i] = (p[i*4]<<24)|(p[i*4+1]<<16)|(p[i*4+2]<<8)|p[i*4+3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i-15],7)^ROR(w[i-15],18)^(w[i-15]>>3);
        uint32_t s1 = ROR(w[i-2],17)^ROR(w[i-2],19)^(w[i-2]>>10);
        w[i] = w[i-16]+s0+w[i-7]+s1;
    }
    uint32_t a=c->h[0],b=c->h[1],cc=c->h[2],d=c->h[3],e=c->h[4],f=c->h[5],g=c->h[6],h=c->h[7];
    for (i = 0; i < 64; i++) {
        uint32_t S1 = ROR(e,6)^ROR(e,11)^ROR(e,25);
        uint32_t ch = (e&f)^(~e&g);
        uint32_t t1 = h+S1+ch+k256[i]+w[i];
        uint32_t S0 = ROR(a,2)^ROR(a,13)^ROR(a,22);
        uint32_t mj = (a&b)^(a&cc)^(b&cc);
        uint32_t t2 = S0+mj;
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;
}
static void sha256_hex(const unsigned char *data, size_t len, char out[65])
{
    sha256_ctx c; const uint32_t h0[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(c.h, h0, sizeof h0); c.len = len; c.buflen = 0;
    while (len >= 64) { sha256_block(&c, data); data += 64; len -= 64; }
    unsigned char tail[128]; size_t tl = len;
    memcpy(tail, data, len); tail[tl++] = 0x80;
    while ((tl % 64) != 56) tail[tl++] = 0;
    uint64_t bits = c.len * 8; int i;
    for (i = 7; i >= 0; i--) tail[tl++] = (unsigned char)(bits >> (i*8));
    for (size_t o = 0; o < tl; o += 64) sha256_block(&c, tail + o);
    for (i = 0; i < 8; i++) sprintf(out + i*8, "%08x", c.h[i]);
    out[64] = 0;
}

/* ---- canonical RGBA8 bitmap ---- */
static unsigned char *canonical_rgba(CGImageRef img, size_t *wOut, size_t *hOut)
{
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    if (!w || !h) return NULL;
    unsigned char *buf = calloc(w * h * 4, 1);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationNone);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGContextRelease(ctx);
    *wOut = w; *hOut = h;
    return buf;
}

static double ssim_rgba(const unsigned char *a, const unsigned char *b, size_t npix)
{
    double total = 0;
    for (int ch = 0; ch < 4; ch++) {
        double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
        for (size_t i = 0; i < npix; i++) {
            double x = a[i*4+ch], y = b[i*4+ch];
            sx += x; sy += y; sxx += x*x; syy += y*y; sxy += x*y;
        }
        double n = (double)npix;
        double mx = sx/n, my = sy/n;
        double vx = sxx/n - mx*mx, vy = syy/n - my*my, cv = sxy/n - mx*my;
        double c1 = 6.5025, c2 = 58.5225;
        total += ((2*mx*my + c1) * (2*cv + c2)) / ((mx*mx + my*my + c1) * (vx + vy + c2));
    }
    return total / 4.0;
}

/* ---- property access ---- */
static CFTypeRef propPath(CFDictionaryRef d, const char *path)
{
    if (!d) return NULL;
    char buf[256]; snprintf(buf, sizeof buf, "%s", path);
    CFTypeRef cur = d;
    char *save = NULL;
    for (char *tok = strtok_r(buf, ".", &save); tok; tok = strtok_r(NULL, ".", &save)) {
        if (!cur || CFGetTypeID(cur) != CFDictionaryGetTypeID()) return NULL;
        CFStringRef key = CFStringCreateWithCString(NULL, tok, kCFStringEncodingUTF8);
        cur = CFDictionaryGetValue((CFDictionaryRef)cur, key);
        CFRelease(key);
        if (!cur) return NULL;
    }
    return cur;
}
static void fmt_value(CFTypeRef v, char *out, size_t cap)
{
    out[0] = 0;
    if (!v) { snprintf(out, cap, "-"); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) CFStringGetCString((CFStringRef)v, out, cap, kCFStringEncodingUTF8);
    else if (t == CFNumberGetTypeID()) {
        CFNumberRef num = (CFNumberRef)v;
        CFNumberType nt = CFNumberGetType(num);
        if (nt == kCFNumberFloat32Type || nt == kCFNumberFloat64Type || nt == kCFNumberFloatType || nt == kCFNumberDoubleType) {
            double d = 0; CFNumberGetValue(num, kCFNumberDoubleType, &d); snprintf(out, cap, "%.6g", d);
        } else {
            long long ll = 0; CFNumberGetValue(num, kCFNumberLongLongType, &ll); snprintf(out, cap, "%lld", ll);
        }
    } else if (t == CFBooleanGetTypeID()) snprintf(out, cap, "%d", CFBooleanGetValue((CFBooleanRef)v));
    else if (t == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)v; CFIndex n = CFArrayGetCount(a); size_t off = 0;
        off += snprintf(out + off, cap - off, "[");
        for (CFIndex i = 0; i < n && off < cap; i++) {
            char eb[128] = ""; fmt_value(CFArrayGetValueAtIndex(a, i), eb, sizeof eb);
            off += snprintf(out + off, cap - off, "%s%s", i ? "," : "", eb);
        }
        snprintf(out + off, cap - off, "]");
    } else snprintf(out, cap, "?type%lu", (unsigned long)t);
}
static void dump_props(const char *name, CFDictionaryRef p)
{
    static const char *keys[] = {
        "PixelWidth","PixelHeight","Depth","ColorModel","HasAlpha","DPIWidth","DPIHeight",
        "ProfileName","IsIndexed","FileSize",
        "{TIFF}.Orientation","{TIFF}.XResolution","{TIFF}.YResolution","{TIFF}.ResolutionUnit",
        "{Exif}.ColorSpace","{Exif}.PixelXDimension","{Exif}.PixelYDimension",
        "{JFIF}.JFIFVersion","{JFIF}.XDensity","{JFIF}.YDensity","{JFIF}.DensityUnit",
        "{PNG}.XPixelsPerMeter","{PNG}.YPixelsPerMeter","{PNG}.Gamma","{PNG}.InterlaceType","{PNG}.sRGBIntent",
        "{GIF}.DelayTime","{GIF}.UnclampedDelayTime","{GIF}.LoopCount",
        "{GIF}.CanvasPixelWidth","{GIF}.CanvasPixelHeight",
        "{TIFF}.Compression","{TIFF}.PhotometricInterpretation","{TIFF}.BitsPerSample",
        "{Exif}.ExposureTime","{Exif}.FNumber","{Exif}.ISOSpeedRatings","{Exif}.DateTimeOriginal",
        "{Exif}.ExifVersion","{Exif}.FocalLength",
        "{TIFF}.Artist","{TIFF}.Make","{TIFF}.Model","{TIFF}.Software","{TIFF}.DateTime",
        "{TIFF}.ImageDescription","{TIFF}.Copyright",
        "{GPS}.Latitude","{GPS}.LatitudeRef","{GPS}.Longitude","{GPS}.LongitudeRef","{GPS}.GPSVersion",
        "{IPTC}.Caption/Abstract",
        "{PNG}.DelayTime","{PNG}.UnclampedDelayTime","{PNG}.CanvasPixelWidth","{PNG}.CanvasPixelHeight","{PNG}.LoopCount",
        "{GIF}.HasGlobalColorMap",
        
        NULL };
    char line[4096] = ""; size_t off = 0;
    for (int i = 0; keys[i]; i++) {
        char vb[512]; fmt_value(propPath(p, keys[i]), vb, sizeof vb);
        off += snprintf(line + off, sizeof line - off, "%s%s=%s", i ? " " : "", keys[i], vb);
    }
    emit("F84 %s props %s", name, line);
}

/* ---- image facts ---- */
static void image_facts(const char *name, const char *kind, CGImageRef img)
{
    if (!img) { emit("F84 %s %s nil", name, kind); return; }
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    int model = cs ? (int)CGColorSpaceGetModel(cs) : -1;
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    CGDataProviderRef prov = CGImageGetDataProvider(img);
    CFDataRef raw = prov ? CGDataProviderCopyData(prov) : NULL;
    char sha[65] = "-"; long rawlen = -1;
    if (raw) { rawlen = (long)CFDataGetLength(raw); sha256_hex(CFDataGetBytePtr(raw), (size_t)rawlen, sha); CFRelease(raw); }
    emit("F84 %s %s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u order=%u model=%d rawlen=%ld rawsha=%s",
         name, kind, CGImageGetWidth(img), CGImageGetHeight(img),
         CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), (unsigned)(bi & kCGBitmapByteOrderMask),
         model, rawlen, sha);
}

static void mean_rgba(const char *name, const char *kind, CGImageRef img)
{
    size_t w = 0, h = 0;
    unsigned char *px = canonical_rgba(img, &w, &h);
    if (!px) { emit("F84 %s %s mean -", name, kind); return; }
    double s[4] = {0,0,0,0};
    for (size_t i = 0; i < w*h; i++) for (int c = 0; c < 4; c++) s[c] += px[i*4+c];
    emit("F84 %s %s mean r=%d g=%d b=%d a=%d", name, kind,
         (int)(s[0]/(w*h) + 0.5), (int)(s[1]/(w*h) + 0.5), (int)(s[2]/(w*h) + 0.5), (int)(s[3]/(w*h) + 0.5));
    free(px);
}

static void image_summary(const char *name, const char *kind, CGImageRef img)
{
    if (!img) { emit("F84 %s %s nil", name, kind); return; }
    CGColorSpaceRef cs = CGImageGetColorSpace(img);
    int model = cs ? (int)CGColorSpaceGetModel(cs) : -1;
    CGBitmapInfo bi = CGImageGetBitmapInfo(img);
    size_t w = 0, h = 0;
    unsigned char *px = canonical_rgba(img, &w, &h);
    int mr = -1, mg = -1, mb = -1, ma = -1;
    if (px && w && h) {
        double s[4] = {0,0,0,0};
        for (size_t i = 0; i < w*h; i++) for (int c = 0; c < 4; c++) s[c] += px[i*4+c];
        mr = (int)(s[0]/(w*h) + 0.5); mg = (int)(s[1]/(w*h) + 0.5);
        mb = (int)(s[2]/(w*h) + 0.5); ma = (int)(s[3]/(w*h) + 0.5);
    }
    free(px);
    emit("F84 %s %s w=%zu h=%zu bpc=%zu bpp=%zu alpha=%u model=%d mean=%d,%d,%d,%d", name, kind,
         CGImageGetWidth(img), CGImageGetHeight(img), CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
         (unsigned)(bi & kCGBitmapAlphaInfoMask), model, mr, mg, mb, ma);
}

static CFStringRef type_name(CFStringRef t)
{
    return t ? t : CFSTR("-");
}

/* ---- fixture sources ---- */
static void probe_fixture(const char *name, const unsigned char *bytes, unsigned long len)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    char n[128];
    if (!src) { emit("F84 %s src nil", name); CFRelease(data); return; }
    size_t count = CGImageSourceGetCount(src);
    CFStringRef type = CGImageSourceGetType(src);
    emit("F84 %s src count=%zu type=%s status=%d primary=%zu",
         name, count, type ? "declared" : "-", (int)CGImageSourceGetStatus(src), CGImageSourceGetPrimaryImageIndex(src));
    if (type) { char tb[128]; CFStringGetCString(type, tb, sizeof tb, kCFStringEncodingUTF8); emit("F84 %s type %s", name, tb); }
    CFDictionaryRef fp = CGImageSourceCopyProperties(src, NULL);
    snprintf(n, sizeof n, "%s file", name); dump_props(n, fp); if (fp) CFRelease(fp);
    for (size_t i = 0; i < count && i < 4; i++) {
        snprintf(n, sizeof n, "%s p%zu", name, i);
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(src, i, NULL);
        dump_props(n, p); if (p) CFRelease(p);
        snprintf(n, sizeof n, "%s i%zu", name, i);
        CGImageRef img = CGImageSourceCreateImageAtIndex(src, i, NULL);
        { char k[16]; snprintf(k, sizeof k, "i%zu", i); image_facts(name, k, img); }
        if (img) CGImageRelease(img);
    }
    CFRelease(src);
    CFRelease(data);
}

/* ---- incremental ---- */
static void probe_incremental(const char *name, const unsigned char *bytes, unsigned long len)
{
    CGImageSourceRef src = CGImageSourceCreateIncremental(NULL);
    char n[128];
    if (!src) { emit("F84 %s nil", name); return; }
    for (int step = 0; step < 4; step++) {
        unsigned long upto = step == 0 ? 0 : step == 1 ? 8 : step == 2 ? len / 2 : len;
        CFDataRef chunk = CFDataCreate(NULL, bytes, (CFIndex)upto);
        CGImageSourceUpdateData(src, chunk, step == 3);
        CFRelease(chunk);
        CFStringRef t = CGImageSourceGetType(src);
        char tb[64] = "-";
        if (t) CFStringGetCString(t, tb, sizeof tb, kCFStringEncodingUTF8);
        emit("F84 %s st%d status=%d count=%zu type=%s", name, step,
             (int)CGImageSourceGetStatus(src), CGImageSourceGetCount(src), tb);
    }
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    snprintf(n, sizeof n, "%s img0", name);
    image_facts(name, "img0", img);
    if (img) CGImageRelease(img);
    CFRelease(src);
}

static void probe_incremental_oneshot(const char *name, const unsigned char *bytes, unsigned long len)
{
    CGImageSourceRef src = CGImageSourceCreateIncremental(NULL);
    if (!src) { emit("F84 %s nil", name); return; }
    CFDataRef all = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceUpdateData(src, all, true);
    CFRelease(all);
    CFStringRef t = CGImageSourceGetType(src);
    char tb[64] = "-";
    if (t) CFStringGetCString(t, tb, sizeof tb, kCFStringEncodingUTF8);
    emit("F84 %s st status=%d count=%zu type=%s", name, (int)CGImageSourceGetStatus(src), CGImageSourceGetCount(src), tb);
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    image_facts(name, "img0", img);
    if (img) CGImageRelease(img);
    CFRelease(src);
}

/* ---- thumbnails ---- */
static void probe_thumb(const char *name, const unsigned char *bytes, unsigned long len, int maxpx, int transform)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    if (!src) { emit("F84 thumb_%s m%d t%d nil", name, maxpx, transform); CFRelease(data); return; }
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailFromImageAlways, kCFBooleanTrue);
    CFNumberRef mx = CFNumberCreate(NULL, kCFNumberIntType, &maxpx);
    CFDictionarySetValue(opts, kCGImageSourceThumbnailMaxPixelSize, mx);
    CFRelease(mx);
    if (transform) CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailWithTransform, kCFBooleanTrue);
    CGImageRef img = CGImageSourceCreateThumbnailAtIndex(src, 0, opts);
    char n[128]; snprintf(n, sizeof n, "thumb_%s_m%d_t%d", name, maxpx, transform);
    image_facts(n, "t", img);
    if (img) { mean_rgba(n, "t", img); CGImageRelease(img); }
    CFRelease(opts);
    CFRelease(src);
    CFRelease(data);
}

/* ---- provider edges ---- */
static void probe_provider(const char *name, CFDataRef data)
{
    CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
    CGImageSourceRef src = CGImageSourceCreateWithDataProvider(prov, NULL);
    CGDataProviderRelease(prov);
    if (!src) { emit("F84 prov_%s src nil", name); return; }
    CFStringRef t = CGImageSourceGetType(src);
    char tb[64] = "-";
    if (t) CFStringGetCString(t, tb, sizeof tb, kCFStringEncodingUTF8);
    emit("F84 prov_%s src count=%zu type=%s status=%d", name, CGImageSourceGetCount(src), tb, (int)CGImageSourceGetStatus(src));
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    image_facts(name, "img0", img);
    if (img) CGImageRelease(img);
    CFRelease(src);
}

/* ---- JPEG marker facts ---- */
static void jpeg_markers(const char *name, CFDataRef jpg)
{
    const unsigned char *p = CFDataGetBytePtr(jpg);
    CFIndex len = CFDataGetLength(jpg);
    char sof[64] = "-", jfif[64] = "-", dqt[64] = "";
    if (len < 4 || p[0] != 0xFF || p[1] != 0xD8) { emit("F84 %s jpg notjpeg len=%ld", name, (long)len); return; }
    CFIndex i = 2;
    while (i + 4 <= len) {
        if (p[i] != 0xFF) break;
        unsigned char m = p[i+1];
        if (m == 0xDA || m == 0xD9) break;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }
        unsigned sl = ((unsigned)p[i+2] << 8) | p[i+3];
        if (sl < 2 || i + 2 + (CFIndex)sl > len) break;
        const unsigned char *s = p + i + 4;
        if ((m == 0xC0 || m == 0xC1 || m == 0xC2) && sl >= 8) {
            snprintf(sof, sizeof sof, "prec=%u w=%u h=%u comps=%u", s[0],
                     ((unsigned)s[3]<<8)|s[4], ((unsigned)s[1]<<8)|s[2], s[5]);
            size_t off = strlen(sof);
            for (unsigned c = 0; c < s[5] && 6 + c*3 + 2 < sl; c++)
                off += snprintf(sof + off, sizeof sof - off, " s%u=%02x", c, s[6 + c*3 + 1]);
        } else if (m == 0xE0 && sl >= 14 && !memcmp(s, "JFIF\0", 5)) {
            snprintf(jfif, sizeof jfif, "ver=%u.%02u unit=%u x=%u y=%u", s[5], s[6], s[7],
                     ((unsigned)s[8]<<8)|s[9], ((unsigned)s[10]<<8)|s[11]);
        } else if (m == 0xDB) {
            size_t off = strlen(dqt);
            off += snprintf(dqt + off, sizeof dqt - off, "%sid%u", off ? "," : "", s[0] & 15);
        }
        i += 2 + sl;
    }
    emit("F84 %s jpg len=%ld sof[%s] jfif[%s] dqt[%s]", name, (long)len, sof, jfif, dqt);
}

static void png_shape(const char *name, CFDataRef png)
{
    const unsigned char *p = CFDataGetBytePtr(png);
    CFIndex n = CFDataGetLength(png), i = 8;
    char seq[512] = "";
    unsigned depth = 0, ctype = 0, phys = 0;
    size_t off = 0;
    if (n < 8 || memcmp(p, "\x89PNG\r\n\x1a\n", 8)) { emit("F84 %s png notpng", name); return; }
    while (i + 12 <= n) {
        unsigned len = ((unsigned)p[i]<<24)|((unsigned)p[i+1]<<16)|((unsigned)p[i+2]<<8)|p[i+3];
        char t[5] = {(char)p[i+4],(char)p[i+5],(char)p[i+6],(char)p[i+7],0};
        const unsigned char *d = p + i + 8;
        if (!depth && !strcmp(t, "IHDR") && len >= 13) { depth = d[8]; ctype = d[9]; }
        if (!strcmp(t, "pHYs") && len >= 9) phys = 1;
        off += snprintf(seq + off, sizeof seq - off, "%s%s", off ? "," : "", t);
        i += 12 + (CFIndex)len;
        if (!strcmp(t, "IEND")) break;
    }
    emit("F84 %s png depth=%u ctype=%u phys=%u chunks=%s", name, depth, ctype, phys, seq);
}

/* ---- destination checks ---- */
static CGImageRef make_pattern(int w, int h)
{
    unsigned char *buf = calloc((size_t)w * h * 4, 1);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(buf, w, h, 8, w * 4, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!ctx) { free(buf); return NULL; }
    CGContextSetShouldAntialias(ctx, false);
    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            CGContextSetRGBFillColor(ctx, (x * 17 % 256) / 255.0, (y * 29 % 256) / 255.0, ((x + y) * 11 % 256) / 255.0, 1);
            CGContextFillRect(ctx, CGRectMake(x, y, 1, 1));
        }
    CGImageRef img = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    free(buf);
    return img;
}

static void probe_dest(const char *name, CFStringRef uti, CFDictionaryRef setProps, CFDictionaryRef addProps,
                       int checkQuality)
{
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, uti, 1, NULL);
    char n[128];
    if (!dst) { emit("F84 %s dst nil", name); CFRelease(out); return; }
    if (setProps) CGImageDestinationSetProperties(dst, setProps);
    CGImageRef img = make_pattern(24, 18);
    emit("F84 %s step add", name);
    if (addProps || checkQuality) CGImageDestinationAddImage(dst, img, addProps);
    else CGImageDestinationAddImage(dst, img, NULL);
    emit("F84 %s step fin", name);
    BOOL ok = CGImageDestinationFinalize(dst);
    emit("F84 %s dst fin=%d len=%s", name, ok ? 1 : 0, ok ? "bytes" : "-");
    if (ok) {
        char ub[64]; CFStringGetCString(uti, ub, sizeof ub, kCFStringEncodingUTF8);
        if (!strcmp(ub, "public.png")) png_shape(name, out);
        else jpeg_markers(name, out);
        emit("F84 %s step src", name);
        CGImageSourceRef src = CGImageSourceCreateWithData(out, NULL);
        if (src) {
            snprintf(n, sizeof n, "%s rt", name);
            emit("F84 %s step props", name);
            CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
            dump_props(n, p); if (p) CFRelease(p);
            emit("F84 %s step img", name);
            CGImageRef rt = CGImageSourceCreateImageAtIndex(src, 0, NULL);
            if (rt) {
                emit("F84 %s step canon", name);
                size_t w1 = 0, h1 = 0, w2 = 0, h2 = 0;
                unsigned char *a = canonical_rgba(img, &w1, &h1);
                unsigned char *b = canonical_rgba(rt, &w2, &h2);
                if (a && b && w1 == w2 && h1 == h2) {
                    double s = ssim_rgba(a, b, w1 * h1);
                    emit("F84 %s sim %.3f ok=%d", name, s, s >= 0.9 ? 1 : 0);
                } else emit("F84 %s sim - ok=0", name);
                free(a); free(b);
                CGImageRelease(rt);
            } else emit("F84 %s rt img nil", name);
            CFRelease(src);
        }
    }
    CGImageRelease(img);
    CFRelease(dst);
    CFRelease(out);
}

static int array_contains(CFArrayRef a, CFStringRef v)
{
    if (!a) return -1;
    for (CFIndex i = 0; i < CFArrayGetCount(a); i++)
        if (CFEqual(CFArrayGetValueAtIndex(a, i), v)) return 1;
    return 0;
}

static void probe_typeids(void)
{
    CFArrayRef src = CGImageSourceCopyTypeIdentifiers();
    CFArrayRef dst = CGImageDestinationCopyTypeIdentifiers();
    emit("F84 typeids src png=%d jpeg=%d gif=%d", array_contains(src, CFSTR("public.png")),
         array_contains(src, CFSTR("public.jpeg")), array_contains(src, CFSTR("com.compuserve.gif")));
    emit("F84 typeids dst png=%d jpeg=%d gif=%d", array_contains(dst, CFSTR("public.png")),
         array_contains(dst, CFSTR("public.jpeg")), array_contains(dst, CFSTR("com.compuserve.gif")));
    if (src) CFRelease(src);
    if (dst) CFRelease(dst);
}

static void probe_url_and_consumer(void)
{
    const char *path = "/tmp/f80-url-out.png";
    unlink(path);
    CFURLRef miss = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/f80-url-out.png"), kCFURLPOSIXPathStyle, false);
    CGImageSourceRef ms = CGImageSourceCreateWithURL(miss, NULL);
    emit("F84 src_url_missing src=%s", ms ? "obj" : "null");
    if (ms) {
        emit("F84 src_url_missing count=%zu type-ok=%d status=%d", CGImageSourceGetCount(ms),
             CGImageSourceGetType(ms) ? 1 : 0, (int)CGImageSourceGetStatus(ms));
        CFRelease(ms);
    }
    if (miss) CFRelease(miss);
    CFURLRef u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/f80-url-out.png"), kCFURLPOSIXPathStyle, false);
    CGImageDestinationRef d = u ? CGImageDestinationCreateWithURL(u, CFSTR("public.png"), 1, NULL) : NULL;
    CGImageRef pat = make_pattern(9, 5);
    emit("F84 dest_url create=%s", d ? "obj" : "null");
    if (d && pat) {
        CGImageDestinationAddImage(d, pat, NULL);
        emit("F84 dest_url fin=%d", CGImageDestinationFinalize(d) ? 1 : 0);
        CGImageSourceRef s = CGImageSourceCreateWithURL(u, NULL);
        emit("F84 dest_url src=%s", s ? "obj" : "null");
        if (s) {
            emit("F84 dest_url count=%zu type-ok=%d", CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0);
            CGImageRef img = CGImageSourceCreateImageAtIndex(s, 0, NULL);
            image_facts("dest_url", "i0", img);
            if (img) CGImageRelease(img);
            CFRelease(s);
        }
        unlink(path);
    }
    if (d) CFRelease(d);
    if (pat) CGImageRelease(pat);
    if (u) CFRelease(u);

    CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef c = CGDataConsumerCreateWithCFData(md);
    CGImageDestinationRef cd = c ? CGImageDestinationCreateWithDataConsumer(c, CFSTR("public.png"), 1, NULL) : NULL;
    pat = make_pattern(7, 3);
    emit("F84 dest_consumer create=%s", cd ? "obj" : "null");
    if (cd && pat) {
        CGImageDestinationAddImage(cd, pat, NULL);
        emit("F84 dest_consumer fin=%d len=%s", CGImageDestinationFinalize(cd) ? 1 : 0,
             CFDataGetLength(md) > 0 ? "bytes" : "-");
        CGImageSourceRef s = CGImageSourceCreateWithData(md, NULL);
        if (s) {
            CGImageRef img = CGImageSourceCreateImageAtIndex(s, 0, NULL);
            image_facts("dest_consumer", "i0", img);
            if (img) CGImageRelease(img);
            CFRelease(s);
        }
    }
    if (pat) CGImageRelease(pat);
    if (cd) CFRelease(cd);
    if (c) CFRelease(c);
    CFRelease(md);
}

static void jpeg_sampling(int qualityPct)
{
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, CFSTR("public.jpeg"), 1, NULL);
    CGImageRef img = make_pattern(8, 8);
    if (!d || !img) { emit("F84 jpeg_sampling q=%d setup-nil", qualityPct); if (d) CFRelease(d); if (img) CGImageRelease(img); CFRelease(out); return; }
    double quality = qualityPct / 100.0;
    CFNumberRef qn = CFNumberCreate(NULL, kCFNumberDoubleType, &quality);
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(props, CFSTR("kCGImageDestinationLossyCompressionQuality"), qn);
    CFRelease(qn);
    CGImageDestinationAddImage(d, img, props);
    BOOL ok = CGImageDestinationFinalize(d);
    CFRelease(props);
    CGImageRelease(img);
    CFRelease(d);
    char samp[64] = "-";
    if (ok) {
        const unsigned char *p = CFDataGetBytePtr(out);
        CFIndex len = CFDataGetLength(out), i = 2;
        while (i + 4 <= len && p[i] == 0xFF) {
            unsigned char m = p[i+1];
            if (m == 0xDA || m == 0xD9) break;
            if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }
            unsigned sl = ((unsigned)p[i+2] << 8) | p[i+3];
            if (sl < 2 || i + 2 + (CFIndex)sl > len) break;
            if (m == 0xC0 || m == 0xC2) {
                const unsigned char *ss = p + i + 4;
                snprintf(samp, sizeof samp, "%x%x%x", ss[7], ss[10], ss[13]);
                break;
            }
            i += 2 + sl;
        }
    }
    emit("F84 jpeg_sampling q=%d ok=%d s=%s", qualityPct, ok ? 1 : 0, samp);
    CFRelease(out);
}


/* ---- F84 additions ---- */
static void probe_16(const char *name, const unsigned char *bytes, unsigned long len)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    if (!src) { emit("F84 %s src nil", name); CFRelease(data); return; }
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    image_facts(name, "i0", img);
    if (img) CGImageRelease(img);
    CFRelease(src); CFRelease(data);
}

static void probe_thumb2(const char *name, const unsigned char *bytes, unsigned long len,
                        size_t index, int maxpx, int transform, int ifAbsent)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    char n[128]; snprintf(n, sizeof n, "thumb_%s_i%zu_m%d_t%d_a%d", name, index, maxpx, transform, ifAbsent);
    if (!src) { emit("F84 %s nil", n); CFRelease(data); return; }
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (ifAbsent) CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailFromImageIfAbsent, kCFBooleanTrue);
    else CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailFromImageAlways, kCFBooleanTrue);
    if (maxpx > 0) {
        CFNumberRef mx = CFNumberCreate(NULL, kCFNumberIntType, &maxpx);
        CFDictionarySetValue(opts, kCGImageSourceThumbnailMaxPixelSize, mx);
        CFRelease(mx);
    }
    if (transform) CFDictionarySetValue(opts, kCGImageSourceCreateThumbnailWithTransform, kCFBooleanTrue);
    CGImageRef img = CGImageSourceCreateThumbnailAtIndex(src, index, opts);
    image_facts(n, "t", img);
    if (img) { mean_rgba(n, "t", img); CGImageRelease(img); }
    CFRelease(opts); CFRelease(src); CFRelease(data);
}

static void probe_incremental_many(const char *name, const unsigned char *bytes, unsigned long len)
{
    CGImageSourceRef src = CGImageSourceCreateIncremental(NULL);
    if (!src) { emit("F84 %s nil", name); return; }
    for (int step = 0; step <= 6; step++) {
        unsigned long upto = (unsigned long)((double)len * step / 6.0);
        CFDataRef chunk = CFDataCreate(NULL, bytes, (CFIndex)upto);
        CGImageSourceUpdateData(src, chunk, step == 6);
        CFRelease(chunk);
        emit("F84 %s st%d status=%d count=%zu", name, step, (int)CGImageSourceGetStatus(src), CGImageSourceGetCount(src));
    }
    CFDataRef all = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceUpdateData(src, all, true);
    emit("F84 %s repeat status=%d count=%zu", name, (int)CGImageSourceGetStatus(src), CGImageSourceGetCount(src));
    CGImageSourceUpdateData(src, all, false);
    emit("F84 %s after status=%d count=%zu", name, (int)CGImageSourceGetStatus(src), CGImageSourceGetCount(src));
    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    image_facts(name, "img0", img);
    if (img) CGImageRelease(img);
    CFRelease(all);
    CFRelease(src);
}

typedef struct { const unsigned char *start; const unsigned char *cur; const unsigned char *end; } prov_state;
static size_t prov_read(void *info, void *buffer, size_t count)
{
    prov_state *st = (prov_state *)info;
    size_t avail = (size_t)(st->end - st->cur);
    if (count > avail) count = avail;
    memcpy(buffer, st->cur, count);
    st->cur += count;
    return count;
}
static off_t prov_skip(void *info, off_t count)
{
    prov_state *st = (prov_state *)info;
    if (count > st->end - st->cur) count = st->end - st->cur;
    st->cur += count;
    return count;
}
static void prov_rewind(void *info) { prov_state *st = (prov_state *)info; st->cur = st->start; }
static void probe_providers2(const unsigned char *bytes, unsigned long len, int which)
{
    const char *path = "/tmp/f80-prov.png";
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(bytes, 1, len, f); fclose(f); }
    if (which == 1) {
        CFURLRef u = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/f80-prov.png"), kCFURLPOSIXPathStyle, false);
        CGDataProviderRef dp = u ? CGDataProviderCreateWithURL(u) : NULL;
        emit("F84 prov2 url=%s", dp ? "obj" : "null");
        if (dp) {
            CGImageSourceRef s = CGImageSourceCreateWithDataProvider(dp, NULL);
            emit("F84 prov2 url-src=%s count=%zu", s ? "obj" : "null", s ? CGImageSourceGetCount(s) : 0);
            if (s) CFRelease(s);
            CGDataProviderRelease(dp);
        }
        if (u) CFRelease(u);
    } else if (which == 2) {
        CGDataProviderRef dp = CGDataProviderCreateWithFilename(path);
        emit("F84 prov2 file=%s", dp ? "obj" : "null");
        if (dp) {
            CGImageSourceRef s = CGImageSourceCreateWithDataProvider(dp, NULL);
            emit("F84 prov2 file-src=%s count=%zu", s ? "obj" : "null", s ? CGImageSourceGetCount(s) : 0);
            if (s) CFRelease(s);
            CGDataProviderRelease(dp);
        }
    } else {
        prov_state st = { bytes, bytes, bytes + len };
        CGDataProviderSequentialCallbacks scb = {0, prov_read, prov_skip, prov_rewind, NULL};
        CGDataProviderRef dp = CGDataProviderCreateSequential((void *)&st, &scb);
        emit("F84 prov2 seq=%s", dp ? "obj" : "null");
        if (dp) {
            CGImageSourceRef s = CGImageSourceCreateWithDataProvider(dp, NULL);
            emit("F84 prov2 seq-src=%s count=%zu", s ? "obj" : "null", s ? CGImageSourceGetCount(s) : 0);
            if (s) CFRelease(s);
            CGDataProviderRelease(dp);
        }
    }
    unlink(path);
}

static void probe_src_options(const unsigned char *bytes, unsigned long len)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(opts, kCGImageSourceTypeIdentifierHint, CFSTR("public.png"));
    CGImageSourceRef s = CGImageSourceCreateWithData(data, opts);
    emit("F84 srcopt hint-ok src=%s type-ok=%d", s ? "obj" : "null", s && CGImageSourceGetType(s) ? 1 : 0);
    if (s) CFRelease(s);
    CFDictionarySetValue(opts, kCGImageSourceTypeIdentifierHint, CFSTR("public.jpeg"));
    s = CGImageSourceCreateWithData(data, opts);
    emit("F84 srcopt hint-wrong src=%s type-ok=%d", s ? "obj" : "null", s && CGImageSourceGetType(s) ? 1 : 0);
    if (s) CFRelease(s);
    CFDictionarySetValue(opts, kCGImageSourceShouldCache, kCFBooleanFalse);
    CFDictionaryRemoveValue(opts, kCGImageSourceTypeIdentifierHint);
    s = CGImageSourceCreateWithData(data, opts);
    emit("F84 srcopt nocache src=%s count=%zu", s ? "obj" : "null", s ? CGImageSourceGetCount(s) : 0);
    if (s) {
        CGImageRef img = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        image_facts("srcopt", "i0", img);
        if (img) CGImageRelease(img);
        CFRelease(s);
    }
    CFRelease(opts);
    CFRelease(data);
}

/* ---- F84: incremental status matrix ---- */
static void probe_inc_steps(const unsigned char *bytes, unsigned long len)
{
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    if (!s) { emit("F84 inc_steps nil"); return; }
    emit("F84 inc_steps pre status=%d stat0=%d count=%zu type=%d",
         (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0),
         CGImageSourceGetCount(s), CGImageSourceGetType(s) ? 1 : 0);
    #define INC_STEP(tag, n, fin, detail) do { \
        CFDataRef _d = CFDataCreate(NULL, bytes, (CFIndex)(n)); \
        CGImageSourceUpdateData(s, _d, (fin)); \
        CFRelease(_d); \
        int _t = CGImageSourceGetType(s) ? 1 : 0; \
        if (detail) { \
            CFDictionaryRef _fp = CGImageSourceCopyProperties(s, NULL); \
            CFDictionaryRef _p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL); \
            CGImageRef _im = CGImageSourceCreateImageAtIndex(s, 0, NULL); \
            int _pw = -1; \
            if (_p) { CFNumberRef _n = (CFNumberRef)CFDictionaryGetValue(_p, CFSTR("PixelWidth")); \
                      if (_n) CFNumberGetValue(_n, kCFNumberIntType, &_pw); } \
            emit("F84 inc_steps %s status=%d stat0=%d count=%zu type=%d file=%d idx0w=%d img=%d", tag, \
                 (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0), CGImageSourceGetCount(s), \
                 _t, _fp ? 1 : 0, _pw, _im ? 1 : 0); \
            if (_im) CGImageRelease(_im); if (_p) CFRelease(_p); if (_fp) CFRelease(_fp); \
        } else { \
            emit("F84 inc_steps %s status=%d stat0=%d count=%zu type=%d", tag, \
                 (int)CGImageSourceGetStatus(s), (int)CGImageSourceGetStatusAtIndex(s, 0), CGImageSourceGetCount(s), _t); \
        } \
    } while (0)
    INC_STEP("u0", 0, false, 1);
    INC_STEP("u12", 12, false, 1);
    INC_STEP("u52", 52, false, 1);
    INC_STEP("ufull", len, false, 1);
    INC_STEP("ufinal", len, true, 1);
    INC_STEP("uafter", len / 2, false, 0);
    #undef INC_STEP
    CFRelease(s);
}

/* ---- F84: GIF file-level animation metadata ---- */
static void gif_frame_info(const char *label, const unsigned char *bytes, unsigned long len)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    if (!src) { emit("F84 gif_meta src nil"); CFRelease(data); return; }
    CFDictionaryRef p = CGImageSourceCopyProperties(src, NULL);
    CFDictionaryRef gd = p ? (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{GIF}")) : NULL;
    CFArrayRef fi = gd ? (CFArrayRef)CFDictionaryGetValue(gd, CFSTR("FrameInfo")) : NULL;
    CFTypeRef cm = gd ? CFDictionaryGetValue(gd, CFSTR("HasGlobalColorMap")) : NULL;
    CFTypeRef lp = gd ? CFDictionaryGetValue(gd, CFSTR("LoopCount")) : NULL;
    CFTypeRef cw = gd ? CFDictionaryGetValue(gd, CFSTR("CanvasPixelWidth")) : NULL;
    CFTypeRef ch = gd ? CFDictionaryGetValue(gd, CFSTR("CanvasPixelHeight")) : NULL;
    int cmv = -1, lpv = -1, cwv = -1, chv = -1;
    if (cm && CFGetTypeID(cm) == CFBooleanGetTypeID()) cmv = CFBooleanGetValue(cm) ? 1 : 0;
    if (lp) CFNumberGetValue(lp, kCFNumberIntType, &lpv);
    if (cw) CFNumberGetValue(cw, kCFNumberIntType, &cwv);
    if (ch) CFNumberGetValue(ch, kCFNumberIntType, &chv);
    char buf[512] = ""; size_t off = 0;
    if (fi) for (CFIndex i = 0; i < CFArrayGetCount(fi) && off < sizeof buf; i++) {
        CFDictionaryRef e = (CFDictionaryRef)CFArrayGetValueAtIndex(fi, i);
        double dt = 0, ut = 0;
        CFNumberRef a = e ? (CFNumberRef)CFDictionaryGetValue(e, CFSTR("DelayTime")) : NULL;
        CFNumberRef b = e ? (CFNumberRef)CFDictionaryGetValue(e, CFSTR("UnclampedDelayTime")) : NULL;
        if (a) CFNumberGetValue(a, kCFNumberDoubleType, &dt);
        if (b) CFNumberGetValue(b, kCFNumberDoubleType, &ut);
        off += snprintf(buf + off, sizeof buf - off, "%s%.3f/%.3f", i ? "," : "", dt, ut);
    }
    emit("F84 %s file frames=%ld [%s] global=%d loop=%d canvas=%dx%d",
         label, fi ? (long)CFArrayGetCount(fi) : -1, buf, cmv, lpv, cwv, chv);
    if (p) CFRelease(p);
    CFRelease(src); CFRelease(data);
}

/* ---- F84: destination matrix ---- */
static CGImageRef make_gray_image(int w, int h)
{
    unsigned char *buf = calloc((size_t)w * h, 1);
    if (!buf) return NULL;
    for (int i = 0; i < w * h; i++) buf[i] = (unsigned char)(i * 37);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, (size_t)w * h, NULL);
    CGImageRef img = CGImageCreate(w, h, 8, 8, w, cs, kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    return img;
}
static CGImageRef make_indexed_image(int w, int h)
{
    unsigned char pal[256 * 3];
    for (int i = 0; i < 256; i++) { pal[i*3] = (unsigned char)i; pal[i*3+1] = (unsigned char)(255 - i); pal[i*3+2] = (unsigned char)(i * 7); }
    unsigned char *buf = calloc((size_t)w * h, 1);
    if (!buf) return NULL;
    for (int i = 0; i < w * h; i++) buf[i] = (unsigned char)(i * 11);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef cs = CGColorSpaceCreateIndexed(rgb, 255, pal);
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, (size_t)w * h, NULL);
    CGImageRef img = CGImageCreate(w, h, 8, 8, w, cs, kCGImageAlphaNone, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(cs);
    CGColorSpaceRelease(rgb);
    return img;
}
static void probe_png_dest(const char *name, CGImageRef img, int decode)
{
    if (!img) { emit("F84 %s image nil", name); return; }
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, CFSTR("public.png"), 1, NULL);
    if (!d) { emit("F84 %s dst nil", name); CGImageRelease(img); CFRelease(out); return; }
    CGImageDestinationAddImage(d, img, NULL);
    BOOL ok = CGImageDestinationFinalize(d);
    char shape[128] = "-";
    if (ok) {
        const unsigned char *p = CFDataGetBytePtr(out);
        if (CFDataGetLength(out) >= 33 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8))
            snprintf(shape, sizeof shape, "depth=%u ctype=%u", p[24], p[25]);
    }
    emit("F84 %s fin=%d %s", name, ok ? 1 : 0, shape);
    if (ok && decode) {
        CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
        emit("F84 %s src=%d count=%zu typeok=%d", name, s ? 1 : 0, s ? CGImageSourceGetCount(s) : 0,
             s && CGImageSourceGetType(s) ? 1 : 0);
        if (s) {
            CGImageRef rt = CGImageSourceCreateImageAtIndex(s, 0, NULL);
            image_summary(name, "i0", rt);
            if (rt) CGImageRelease(rt);
            CFRelease(s);
        }
    }
    CFRelease(d); CFRelease(out);
    CGImageRelease(img);
}
static void probe_dest_rt(const char *name, CFStringRef uti)
{
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef d = CGImageDestinationCreateWithData(out, uti, 1, NULL);
    if (!d) { emit("F84 %s dst nil", name); CFRelease(out); return; }
    CGImageRef img = make_pattern(24, 18);
    CGImageDestinationAddImage(d, img, NULL);
    BOOL ok = CGImageDestinationFinalize(d);
    emit("F84 %s fin=%d", name, ok ? 1 : 0);
    if (ok) {
        CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
        emit("F84 %s src=%d count=%zu typeok=%d", name, s ? 1 : 0, s ? CGImageSourceGetCount(s) : 0,
             s && CGImageSourceGetType(s) ? 1 : 0);
        if (s) {
            CGImageRef rt = CGImageSourceCreateImageAtIndex(s, 0, NULL);
            if (rt) { mean_rgba(name, "i0", rt); CGImageRelease(rt); }
            else emit("F84 %s i0 nil", name);
            CFRelease(s);
        }
    }
    CGImageRelease(img); CFRelease(d); CFRelease(out);
}

/* ---- F84: direct-access data provider ---- */
typedef struct { const unsigned char *bytes; size_t len; } direct_state;
static size_t direct_get_bytes_at(void *info, void *buffer, off_t position, size_t count)
{
    direct_state *st = (direct_state *)info;
    if (position < 0 || (size_t)position >= st->len) return 0;
    size_t avail = st->len - (size_t)position;
    if (count > avail) count = avail;
    memcpy(buffer, st->bytes + position, count);
    return count;
}
static void probe_direct_provider(const unsigned char *bytes, unsigned long len)
{
    direct_state st = { bytes, len };
    CGDataProviderDirectCallbacks cb = {0, NULL, NULL, direct_get_bytes_at, NULL};
    CGDataProviderRef dp = CGDataProviderCreateDirect(&st, (off_t)len, &cb);
    emit("F84 prov_direct dp=%d", dp ? 1 : 0);
    if (!dp) return;
    CGImageSourceRef s = CGImageSourceCreateWithDataProvider(dp, NULL);
    emit("F84 prov_direct src=%d count=%zu typeok=%d", s ? 1 : 0, s ? CGImageSourceGetCount(s) : 0,
         s && CGImageSourceGetType(s) ? 1 : 0);
    if (s) {
        CGImageRef img = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        image_facts("prov_direct", "i0", img);
        if (img) CGImageRelease(img);
        CFRelease(s);
    }
    CGDataProviderRelease(dp);
}

/* ---- F84: APNG frame metadata ---- */
static void apng_meta(const unsigned char *bytes, unsigned long len)
{
    CFDataRef data = CFDataCreate(NULL, bytes, (CFIndex)len);
    CGImageSourceRef src = CGImageSourceCreateWithData(data, NULL);
    if (!src) { emit("F84 apng_meta src nil"); CFRelease(data); return; }
    size_t count = CGImageSourceGetCount(src);
    CFDictionaryRef fp = CGImageSourceCopyProperties(src, NULL);
    CFDictionaryRef pd = fp ? (CFDictionaryRef)CFDictionaryGetValue(fp, CFSTR("{PNG}")) : NULL;
    int loop = -1, cw = -1, ch = -1;
    CFNumberRef n;
    if (pd && (n = (CFNumberRef)CFDictionaryGetValue(pd, CFSTR("LoopCount")))) CFNumberGetValue(n, kCFNumberIntType, &loop);
    if (pd && (n = (CFNumberRef)CFDictionaryGetValue(pd, CFSTR("CanvasPixelWidth")))) CFNumberGetValue(n, kCFNumberIntType, &cw);
    if (pd && (n = (CFNumberRef)CFDictionaryGetValue(pd, CFSTR("CanvasPixelHeight")))) CFNumberGetValue(n, kCFNumberIntType, &ch);
    CFArrayRef fi = pd ? (CFArrayRef)CFDictionaryGetValue(pd, CFSTR("FrameInfo")) : NULL;
    char buf[512] = ""; size_t off = 0;
    if (fi) for (CFIndex i = 0; i < CFArrayGetCount(fi) && off < sizeof buf; i++) {
        CFDictionaryRef e = (CFDictionaryRef)CFArrayGetValueAtIndex(fi, i);
        double dt = -1;
        CFNumberRef a = e ? (CFNumberRef)CFDictionaryGetValue(e, CFSTR("DelayTime")) : NULL;
        if (a) CFNumberGetValue(a, kCFNumberDoubleType, &dt);
        off += snprintf(buf + off, sizeof buf - off, "%s%.3f", i ? "," : "", dt);
    }
    emit("F84 apng_meta count=%zu file loop=%d canvas=%dx%d frames=%ld [%s]",
         count, loop, cw, ch, fi ? (long)CFArrayGetCount(fi) : -1, buf);
    if (fp) CFRelease(fp);
    for (size_t i = 0; i < count && i < 4; i++) {
        CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(src, i, NULL);
        if (!p) { emit("F84 apng_meta p%zu nil", i); continue; }
        CFDictionaryRef g = (CFDictionaryRef)CFDictionaryGetValue(p, CFSTR("{PNG}"));
        double dt = -1, ut = -1; int w = -1, h = -1, dp = -1, ha = -1;
        char cm[32] = "-";
        if (g && (n = (CFNumberRef)CFDictionaryGetValue(g, CFSTR("DelayTime")))) CFNumberGetValue(n, kCFNumberDoubleType, &dt);
        if (g && (n = (CFNumberRef)CFDictionaryGetValue(g, CFSTR("UnclampedDelayTime")))) CFNumberGetValue(n, kCFNumberDoubleType, &ut);
        if ((n = (CFNumberRef)CFDictionaryGetValue(p, CFSTR("PixelWidth")))) CFNumberGetValue(n, kCFNumberIntType, &w);
        if ((n = (CFNumberRef)CFDictionaryGetValue(p, CFSTR("PixelHeight")))) CFNumberGetValue(n, kCFNumberIntType, &h);
        if ((n = (CFNumberRef)CFDictionaryGetValue(p, CFSTR("Depth")))) CFNumberGetValue(n, kCFNumberIntType, &dp);
        CFStringRef cms = (CFStringRef)CFDictionaryGetValue(p, CFSTR("ColorModel"));
        if (cms) CFStringGetCString(cms, cm, sizeof cm, kCFStringEncodingUTF8);
        CFBooleanRef hb = (CFBooleanRef)CFDictionaryGetValue(p, CFSTR("HasAlpha"));
        if (hb) ha = CFBooleanGetValue(hb) ? 1 : 0;
        emit("F84 apng_meta p%zu w=%d h=%d depth=%d cm=%s alpha=%d delay=%.3f unclamped=%.3f", i, w, h, dp, cm, ha, dt, ut);
        CFRelease(p);
    }
    CFRelease(src); CFRelease(data);
}

/* ---- F84 additions ---- */
#import <ImageIO/CGImageMetadata.h>
#import <ImageIO/CGImageAnimation.h>
extern const CFStringRef kCGImageSourceSubsampleFactor;
extern const CFStringRef kCGImageSourceShouldCacheImmediately;
bool CGImageSourceCanAnimate(CGImageSourceRef source);
CFArrayRef CGImageSourceCopyTypeExtensions(void);
CFStringRef CGImageSourceGetTypeWithExtension(CFStringRef extension);
CGImageMetadataRef CGImageMetadataCreateFromMetadataProperties(CFDictionaryRef properties);
void CGImageDestinationAddImageFromSourceWithMetadata(CGImageDestinationRef dst, CGImageSourceRef source, size_t index, CGImageMetadataRef metadata, CFDictionaryRef options);

static CFMutableDictionaryRef f84dict(void)
{
    return CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}
static void f84seti(CFMutableDictionaryRef d, CFStringRef k, long v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberLongType, &v);
    CFDictionarySetValue(d, k, n); CFRelease(n);
}
static void f84setd(CFMutableDictionaryRef d, CFStringRef k, double v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
    CFDictionarySetValue(d, k, n); CFRelease(n);
}
static CGImageSourceRef f84src(const unsigned char *b, unsigned long len)
{
    CFDataRef d = CFDataCreate(NULL, b, (CFIndex)len);
    CGImageSourceRef s = d ? CGImageSourceCreateWithData(d, NULL) : NULL;
    if (d) CFRelease(d);
    return s;
}
static void f84px0(const char *name, const char *kind, CGImageRef img)
{
    size_t w = 0, h = 0;
    unsigned char *px = img ? canonical_rgba(img, &w, &h) : NULL;
    if (!px || w < 2) { emit("F84 %s %s px -", name, kind); free(px); return; }
    emit("F84 %s %s px0=%d,%d,%d,%d px1=%d,%d,%d,%d", name, kind,
         px[0], px[1], px[2], px[3], px[4], px[5], px[6], px[7]);
    free(px);
}
static void f84reopen(const char *name, CFDataRef data)
{
    CGImageSourceRef s = data ? CGImageSourceCreateWithData(data, NULL) : NULL;
    if (!s) { emit("F84 %s reopen nil", name); return; }
    emit("F84 %s reopen count=%zu", name, CGImageSourceGetCount(s));
    char pn[96], kn[16];
    snprintf(pn, sizeof pn, "%s p0", name);
    CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
    dump_props(pn, p); if (p) CFRelease(p);
    CGImageRef img = CGImageSourceCreateImageAtIndex(s, 0, NULL);
    snprintf(kn, sizeof kn, "i0");
    image_summary(name, kn, img);
    f84px0(name, "px0", img);
    if (img) CGImageRelease(img);
    CFRelease(s);
}
static int f84count_soi(CFDataRef d)
{
    if (!d) return -1;
    const unsigned char *b = CFDataGetBytePtr(d); CFIndex n = CFDataGetLength(d);
    int c = 0;
    for (CFIndex i = 0; i + 1 < n; i++) if (b[i] == 0xFF && b[i + 1] == 0xD8) c++;
    return c;
}
static void f84pnginfo(const char *name, CFDataRef d)
{
    const unsigned char *b = d ? CFDataGetBytePtr(d) : NULL;
    CFIndex n = d ? CFDataGetLength(d) : 0;
    char seq[1024] = ""; unsigned depth = 0, ctype = 0;
    CFIndex pos = 8;
    while (b && pos + 12 <= n) {
        unsigned ln = ((unsigned)b[pos] << 24) | (b[pos + 1] << 16) | (b[pos + 2] << 8) | b[pos + 3];
        char t[5]; memcpy(t, b + pos + 4, 4); t[4] = 0;
        if (!strcmp(t, "IHDR") && ln >= 10) { depth = b[pos + 16]; ctype = b[pos + 17]; }
        if (!strcmp(t, "acTL") && pos + 16 <= n) {
            unsigned fr = ((unsigned)b[pos + 8] << 24) | (b[pos + 9] << 16) | (b[pos + 10] << 8) | b[pos + 11];
            unsigned pl = ((unsigned)b[pos + 12] << 24) | (b[pos + 13] << 16) | (b[pos + 14] << 8) | b[pos + 15];
            char e[64]; snprintf(e, sizeof e, "%sacTL(%u,%u)", seq[0] ? "," : "", fr, pl);
            strncat(seq, e, sizeof seq - strlen(seq) - 1);
        } else if (!strcmp(t, "fcTL") && pos + 38 <= n) {
            unsigned sq = ((unsigned)b[pos + 8] << 24) | (b[pos + 9] << 16) | (b[pos + 10] << 8) | b[pos + 11];
            unsigned dn = ((unsigned)b[pos + 28] << 8) | b[pos + 29];
            unsigned dd = ((unsigned)b[pos + 30] << 8) | b[pos + 31];
            char e[64]; snprintf(e, sizeof e, "%sfcTL(%u,%u/%u)", seq[0] ? "," : "", sq, dn, dd);
            strncat(seq, e, sizeof seq - strlen(seq) - 1);
        } else {
            char e[32]; snprintf(e, sizeof e, "%s%s", seq[0] ? "," : "", t);
            strncat(seq, e, sizeof seq - strlen(seq) - 1);
        }
        pos += 12 + (CFIndex)ln;
        if (!strcmp(t, "IEND")) break;
    }
    emit("F84 %s png depth=%u ctype=%u chunks=%s", name, depth, ctype, seq);
}
static void f84gifinfo(const char *name, CFDataRef d)
{
    const unsigned char *b = d ? CFDataGetBytePtr(d) : NULL;
    CFIndex n = d ? CFDataGetLength(d) : 0;
    char delays[256] = ""; int loop = -999;
    for (CFIndex i = 0; b && i + 4 < n; i++) {
        if (b[i] == 0x21 && b[i + 1] == 0xF9 && b[i + 2] == 4 && i + 7 < n) {
            int cs = b[i + 4] | (b[i + 5] << 8);
            char e[32]; snprintf(e, sizeof e, "%s%d", delays[0] ? "," : "", cs);
            strncat(delays, e, sizeof delays - strlen(delays) - 1);
        }
        if (b[i] == 'N' && i + 16 < n && !memcmp(b + i, "NETSCAPE2.0", 11)) {
            CFIndex j = i + 11;
            if (b[j] == 3 && b[j + 1] == 1 && j + 3 < n) loop = b[j + 2] | (b[j + 3] << 8);
        }
    }
    emit("F84 %s gif delays=%s loop=%d", name, delays[0] ? delays : "-", loop);
}
static CGImageRef f84alpha_image(int w, int h)
{
    unsigned char *buf = calloc((size_t)w * h * 4, 1);
    if (!buf) return NULL;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            unsigned char *p = buf + ((size_t)y * w + x) * 4;
            if (x < w / 2) { p[0] = 200; p[1] = 30; p[2] = 30; p[3] = 0; }
            else { p[0] = 30; p[1] = 30; p[2] = 200; p[3] = 255; }
        }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, buf, (size_t)w * h * 4, NULL);
    CGImageRef img = CGImageCreate(w, h, 8, 32, w * 4, cs,
        kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp); CGColorSpaceRelease(cs);
    return img;
}
static void f84thumb_dims(const char *name, CFDataRef d)
{
    const unsigned char *b = CFDataGetBytePtr(d); CFIndex n = CFDataGetLength(d);
    int soi = 0; CFIndex second = -1;
    for (CFIndex i = 0; i + 1 < n; i++) if (b[i] == 0xFF && b[i + 1] == 0xD8) { soi++; if (soi == 2) second = i; }
    int tw = -1, th = -1;
    if (second > 0) {
        CFDataRef td = CFDataCreate(NULL, b + second, n - second);
        CGImageSourceRef s = CGImageSourceCreateWithData(td, NULL);
        CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
        if (im) { tw = (int)CGImageGetWidth(im); th = (int)CGImageGetHeight(im); CGImageRelease(im); }
        if (s) CFRelease(s);
        CFRelease(td);
    }
    emit("F84 %s thumb soi=%d dims=%dx%d", name, soi, tw, th);
}

/* ---- new fixtures ---- */
static void f84_fixtures(void)
{
    probe_fixture("fx_png16rgb", kFx84Png16Rgb, kFx84Png16RgbLen);
    probe_fixture("fx_apng2", kFx84Apng2, kFx84Apng2Len);
    probe_fixture("fx_apng00", kFx84Apng00, kFx84Apng00Len);
    probe_fixture("fx_tiff2p", kFx84Tiff2p, kFx84Tiff2pLen);
    probe_fixture("fx_jpegstr", kFx84JpegStr, kFx84JpegStrLen);
    probe_fixture("fx_jpegthumb", kFx84JpegThumb, kFx84JpegThumbLen);
    /* embedded thumbnail extraction + subsample/aux on new fixtures */
    {
        CGImageSourceRef s = f84src(kFx84JpegThumb, kFx84JpegThumbLen);
        CFMutableDictionaryRef o = f84dict();
        CFDictionarySetValue(o, kCGImageSourceCreateThumbnailFromImageIfAbsent, kCFBooleanTrue);
        f84seti(o, kCGImageSourceThumbnailMaxPixelSize, 160);
        CGImageRef t = s ? CGImageSourceCreateThumbnailAtIndex(s, 0, o) : NULL;
        emit("F84 f84jpegthumb ifabsent w=%zu h=%zu", t ? CGImageGetWidth(t) : 0, t ? CGImageGetHeight(t) : 0);
        mean_rgba("f84jpegthumb", "ifabsent", t);
        if (t) CGImageRelease(t);
        CFRelease(o);
        if (s) CFRelease(s);
    }
    {
        CGImageSourceRef s = f84src(kFx84Apng2, kFx84Apng2Len);
        for (size_t i = 0; s && i < CGImageSourceGetCount(s); i++) {
            char kn[16]; snprintf(kn, sizeof kn, "f%zu", i);
            CGImageRef img = CGImageSourceCreateImageAtIndex(s, i, NULL);
            image_summary("fx_apng2", kn, img);
            f84px0("fx_apng2", kn, img);
            if (img) CGImageRelease(img);
        }
        if (s) CFRelease(s);
    }
}

/* ---- source breadth: subsample, aux, cache, animation-capability, type helpers ---- */
static void f84_sub_one(const char *name, const unsigned char *b, unsigned long len, long factor)
{
    CGImageSourceRef s = f84src(b, len);
    CFMutableDictionaryRef o = f84dict();
    f84seti(o, kCGImageSourceSubsampleFactor, factor);
    CGImageRef img = s ? CGImageSourceCreateImageAtIndex(s, 0, o) : NULL;
    char kn[32]; snprintf(kn, sizeof kn, "sub%ld", factor);
    image_summary(name, kn, img);
    if (img) CGImageRelease(img);
    CFRelease(o);
    if (s) CFRelease(s);
}
static void f84_source_breadth(void)
{
    f84_sub_one("f84sub_jpeg", kFxJpegPlain, kFxJpegPlainLen, 2);
    f84_sub_one("f84sub_jpeg", kFxJpegPlain, kFxJpegPlainLen, 4);
    f84_sub_one("f84sub_jpeg", kFxJpegPlain, kFxJpegPlainLen, 8);
    f84_sub_one("f84sub_png", kFxPngDpi, kFxPngDpiLen, 2);
    f84_sub_one("f84sub_png", kFxPngDpi, kFxPngDpiLen, 4);
    f84_sub_one("f84sub_png", kFxPngDpi, kFxPngDpiLen, 8);
    f84_sub_one("f84sub_tiff", kFxTiffLeRgb, kFxTiffLeRgbLen, 2);
    /* aux + remcache + cananimate */
    struct { const char *nm; const unsigned char *b; unsigned long len; } fx[4] = {
        {"jpeg", kFxJpegPlain, kFxJpegPlainLen}, {"png", kFxPngDpi, kFxPngDpiLen},
        {"gif", kFxGif3, kFxGif3Len}, {"apng", kFx84Apng2, kFx84Apng2Len} };
    for (int i = 0; i < 4; i++) {
        CGImageSourceRef s = f84src(fx[i].b, fx[i].len);
        CFDictionaryRef aux = s ? CGImageSourceCopyAuxiliaryDataInfoAtIndex(s, 0, kCGImageAuxiliaryDataTypeDepth) : NULL;
        emit("F84 f84src_%s aux=%s", fx[i].nm, aux ? "obj" : "null");
        if (aux) CFRelease(aux);
        CGImageRef a = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
        char nm[64]; snprintf(nm, sizeof nm, "f84remcache_%s", fx[i].nm);
        image_summary(nm, "before", a);
        if (s) CGImageSourceRemoveCacheAtIndex(s, 0);
        CGImageRef bimg = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
        image_summary(nm, "after", bimg);
        if (a) CGImageRelease(a);
        if (bimg) CGImageRelease(bimg);
        if (s) CFRelease(s);
    }
    CFStringRef t1 = CGImageSourceGetTypeWithExtension(CFSTR("png"));
    char tb[128] = "-";
    if (t1) CFStringGetCString(t1, tb, sizeof tb, kCFStringEncodingUTF8);
    emit("F84 f84src typeext png=%s", tb);
    CFStringRef t2 = CGImageSourceGetTypeWithExtension(CFSTR("zzzqqq"));
    emit("F84 f84src typeext unknown=%s", t2 ? "obj" : "null");
    /* const string values */
    struct { const char *nm; CFStringRef v; } cs[8] = {
        {"SubsampleFactor", kCGImageSourceSubsampleFactor},
        {"ShouldCacheImmediately", kCGImageSourceShouldCacheImmediately},
        {"DestMaxPixelSize", CFSTR("kCGImageDestinationImageMaxPixelSize")},
        {"EmbedThumbnail", CFSTR("kCGImageDestinationEmbedThumbnail")},
        {"DestBGColor", CFSTR("kCGImageDestinationBackgroundColor")},
        {"OptimizeSharing", CFSTR("kCGImageDestinationOptimizeColorForSharing")},
        {"DestMetadata", CFSTR("kCGImageDestinationMetadata")},
        {"AnimStartIndex", kCGImageAnimationStartIndex} };
    for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        char vb[128] = "-";
        if (cs[i].v) CFStringGetCString(cs[i].v, vb, sizeof vb, kCFStringEncodingUTF8);
        emit("F84 f84const %s=%s", cs[i].nm, vb);
    }
    emit("F84 f84const typeids src=%d dst=%d meta=%d tag=%d",
         CGImageSourceGetTypeID() != 0 ? 1 : 0, CGImageDestinationGetTypeID() != 0 ? 1 : 0,
         CGImageMetadataGetTypeID() != 0 ? 1 : 0, CGImageMetadataTagGetTypeID() != 0 ? 1 : 0);
}

/* ---- metadata object surface ---- */
static void f84fmt_tagvalue(CFTypeRef v, char *out, size_t cap)
{
    out[0] = 0;
    if (!v) { snprintf(out, cap, "-"); return; }
    if (CFGetTypeID(v) == CFArrayGetTypeID()) {
        CFArrayRef a = (CFArrayRef)v; CFIndex n = CFArrayGetCount(a);
        size_t off = snprintf(out, cap, "array%ld=", (long)n);
        for (CFIndex i = 0; i < n && off < cap; i++) {
            CFTypeRef e = CFArrayGetValueAtIndex(a, i);
            char eb[256] = "";
            if (e && CFGetTypeID(e) == CGImageMetadataTagGetTypeID()) {
                CFTypeRef tv = CGImageMetadataTagCopyValue((CGImageMetadataTagRef)e);
                fmt_value(tv, eb, sizeof eb);
                if (tv) CFRelease(tv);
            } else fmt_value(e, eb, sizeof eb);
            off += snprintf(out + off, cap - off, "%s%s", i ? "," : "", eb);
        }
        return;
    }
    fmt_value(v, out, cap);
}
static void f84_meta_dump(const char *name, CGImageMetadataRef md)
{
    if (!md) { emit("F84 %s meta null", name); return; }
    CFArrayRef tags = CGImageMetadataCopyTags(md);
    CFIndex n = tags ? CFArrayGetCount(tags) : 0;
    emit("F84 %s meta n=%ld", name, (long)n);
    char (*keys)[160] = calloc(n ? n : 1, sizeof *keys);
    for (CFIndex i = 0; i < n; i++) {
        CGImageMetadataTagRef t = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, i);
        CFStringRef px = CGImageMetadataTagCopyPrefix(t);
        CFStringRef nm = CGImageMetadataTagCopyName(t);
        char pb[64] = "-", nb[96] = "-";
        if (px) { CFStringGetCString(px, pb, sizeof pb, kCFStringEncodingUTF8); CFRelease(px); }
        if (nm) { CFStringGetCString(nm, nb, sizeof nb, kCFStringEncodingUTF8); CFRelease(nm); }
        snprintf(keys[i], sizeof keys[i], "%s:%s", pb, nb);
    }
    for (CFIndex i = 0; i < n; i++)
        for (CFIndex j = i + 1; j < n; j++)
            if (strcmp(keys[j], keys[i]) < 0) { char tmp[160]; memcpy(tmp, keys[i], 160); memcpy(keys[i], keys[j], 160); memcpy(keys[j], tmp, 160); }
    for (CFIndex i = 0; i < n; i++) {
        for (CFIndex j = 0; j < n; j++) {
            if (strcmp(keys[i], keys[j])) continue;
            /* find tag with this key (first unused match by scanning order) */
            static char used[256];
            memset(used, 0, sizeof used);
            break;
        }
        (void)i;
    }
    /* emit in sorted order by re-scanning tags for each sorted key */
    char used2[256]; memset(used2, 0, sizeof used2);
    for (CFIndex i = 0; i < n; i++) {
        for (CFIndex j = 0; j < n && j < 256; j++) {
            if (used2[j]) continue;
            CGImageMetadataTagRef t = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, j);
            CFStringRef px = CGImageMetadataTagCopyPrefix(t);
            CFStringRef nm = CGImageMetadataTagCopyName(t);
            char pb[64] = "-", nb[96] = "-", kb[160];
            if (px) { CFStringGetCString(px, pb, sizeof pb, kCFStringEncodingUTF8); CFRelease(px); }
            if (nm) { CFStringGetCString(nm, nb, sizeof nb, kCFStringEncodingUTF8); CFRelease(nm); }
            snprintf(kb, sizeof kb, "%s:%s", pb, nb);
            if (strcmp(kb, keys[i])) continue;
            used2[j] = 1;
            CFTypeRef val = CGImageMetadataTagCopyValue(t);
            char vb[512] = "";
            f84fmt_tagvalue(val, vb, sizeof vb);
            if (val) CFRelease(val);
            emit("F84 %s tag %s type=%d val=%s", name, kb, (int)CGImageMetadataTagGetType(t), vb);
            break;
        }
    }
    free(keys);
    if (tags) CFRelease(tags);
}
static void f84_metadata(void)
{
    struct { CFStringRef v; const char *nm; } ns[6] = {
        {kCGImageMetadataNamespaceTIFF, "NsTIFF"}, {kCGImageMetadataNamespaceExif, "NsExif"},
        {kCGImageMetadataPrefixTIFF, "PxTIFF"}, {kCGImageMetadataPrefixExif, "PxExif"},
        {CFSTR("kCGImageDestinationMetadata"), "DestMetadata"},
        {CFSTR("kCGImageMetadataShouldExcludeGPS"), "ExclGPS"} };
    for (unsigned i = 0; i < 6; i++) {
        char tb[256] = "-";
        if (ns[i].v) CFStringGetCString(ns[i].v, tb, sizeof tb, kCFStringEncodingUTF8);
        emit("F84 f84meta const_%s=%s", ns[i].nm, tb);
    }
    CGImageSourceRef s = f84src(kFxJpegExifFull, kFxJpegExifFullLen);
    CGImageMetadataRef md = s ? CGImageSourceCopyMetadataAtIndex(s, 0, NULL) : NULL;
    f84_meta_dump("f84meta_jpeg", md);
    if (md) CFRelease(md);
    if (s) CFRelease(s);
    CGImageSourceRef sp = f84src(kFxPngDpi, kFxPngDpiLen);
    CGImageMetadataRef mp = sp ? CGImageSourceCopyMetadataAtIndex(sp, 0, NULL) : NULL;
    f84_meta_dump("f84meta_png", mp);
    if (mp) CFRelease(mp);
    if (sp) CFRelease(sp);
    CGImageSourceRef sj = f84src(kFxJpegPlain, kFxJpegPlainLen);
    CGImageMetadataRef mj = sj ? CGImageSourceCopyMetadataAtIndex(sj, 0, NULL) : NULL;
    f84_meta_dump("f84meta_jpegplain", mj);
    if (mj) CFRelease(mj);
    if (sj) CFRelease(sj);
    /* mutable create + tag getters */
    CGMutableImageMetadataRef mm = CGImageMetadataCreateMutable();
    emit("F84 f84meta mutable=%s", mm ? "obj" : "null");
    if (mm) {
        CFStringRef val = CFSTR("50/1");
        CGImageMetadataTagRef tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif,
            kCGImageMetadataPrefixExif, CFSTR("FocalLength"), kCGImageMetadataTypeString, val);
        emit("F84 f84meta tagcreate=%s", tg ? "obj" : "null");
        if (tg) {
            CFStringRef a1 = CGImageMetadataTagCopyNamespace(tg);
            CFStringRef a2 = CGImageMetadataTagCopyPrefix(tg);
            CFStringRef a3 = CGImageMetadataTagCopyName(tg);
            CFTypeRef a4 = CGImageMetadataTagCopyValue(tg);
            char b1[128] = "-", b2[64] = "-", b3[96] = "-", b4[128] = "-";
            if (a1) { CFStringGetCString(a1, b1, sizeof b1, kCFStringEncodingUTF8); CFRelease(a1); }
            if (a2) { CFStringGetCString(a2, b2, sizeof b2, kCFStringEncodingUTF8); CFRelease(a2); }
            if (a3) { CFStringGetCString(a3, b3, sizeof b3, kCFStringEncodingUTF8); CFRelease(a3); }
            if (a4) { fmt_value(a4, b4, sizeof b4); CFRelease(a4); }
            emit("F84 f84meta tagget ns=%s prefix=%s name=%s type=%d val=%s copytagmatch=%s",
                 b1, b2, b3, (int)CGImageMetadataTagGetType(tg), b4,
                 CGImageMetadataCopyTagMatchingImageProperty(mm, CFSTR("{Exif}"), CFSTR("FocalLength")) ? "obj" : "null");
            CFRelease(tg);
        }
        CFArrayRef mt = CGImageMetadataCopyTags(mm);
        emit("F84 f84meta mutable_ntags=%ld", mt ? (long)CFArrayGetCount(mt) : -1L);
        if (mt) CFRelease(mt);
        CFRelease(mm);
    }
}

/* ---- destination breadth ---- */
static void f84_dest_maxpx(void)
{
    CGImageRef pat = make_pattern(24, 18);
    struct { const char *nm; CFStringRef uti; int viaSet; } cases[3] = {
        {"f84maxpx_png", CFSTR("public.png"), 0},
        {"f84maxpx_pngset", CFSTR("public.png"), 1},
        {"f84maxpx_jpg", CFSTR("public.jpeg"), 0} };
    for (int i = 0; i < 3; i++) {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, cases[i].uti, 1, NULL);
        CFMutableDictionaryRef ap = f84dict();
        f84seti(ap, CFSTR("kCGImageDestinationImageMaxPixelSize"), 8);
        if (d && cases[i].viaSet) CGImageDestinationSetProperties(d, ap);
        if (d && pat) CGImageDestinationAddImage(d, pat, cases[i].viaSet ? NULL : ap);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 %s fin=%d nonzero=%d", cases[i].nm, ok ? 1 : 0, CFDataGetLength(md) > 0 ? 1 : 0);
        if (ok) f84reopen(cases[i].nm, md);
        CFRelease(ap);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    if (pat) CGImageRelease(pat);
}
static void f84_dest_thumb_bg_share(void)
{
    CGImageRef pat = make_pattern(24, 18);
    for (int v = -1; v <= 1; v++) {
        const char *nm = v < 0 ? "f84thumb_jpgfalse" : v > 0 ? "f84thumb_jpgtrue" : "f84thumb_jpgabsent";
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        CFMutableDictionaryRef ap = NULL;
        if (v != 0) { ap = f84dict(); CFDictionarySetValue(ap, CFSTR("kCGImageDestinationEmbedThumbnail"), v > 0 ? kCFBooleanTrue : kCFBooleanFalse); }
        if (d && pat) CGImageDestinationAddImage(d, pat, ap);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 %s fin=%d", nm, ok ? 1 : 0);
        if (ok) f84thumb_dims(nm, md);
        if (ap) CFRelease(ap);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        CFMutableDictionaryRef ap = f84dict();
        CFDictionarySetValue(ap, CFSTR("kCGImageDestinationEmbedThumbnail"), kCFBooleanTrue);
        if (d && pat) CGImageDestinationAddImage(d, pat, ap);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84thumb_png fin=%d", ok ? 1 : 0);
        if (ok) f84pnginfo("f84thumb_png", md);
        CFRelease(ap); if (d) CFRelease(d); CFRelease(md);
    }
    if (pat) CGImageRelease(pat);
    /* background color on real-alpha image */
    CGImageRef aimg = f84alpha_image(16, 12);
    for (int v = 0; v < 2; v++) {
        const char *nm = v ? "f84bg_green" : "f84bg_none";
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        CFMutableDictionaryRef ap = f84dict();
        if (v == 1) {
            CGColorRef cc = CGColorCreateGenericRGB(0, 1, 0, 1);
            CFDictionarySetValue(ap, CFSTR("kCGImageDestinationBackgroundColor"), cc);
            CGColorRelease(cc);
        }
        if (d && aimg) CGImageDestinationAddImage(d, aimg, ap);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 %s fin=%d", nm, ok ? 1 : 0);
        if (ok) {
            CGImageSourceRef s = CGImageSourceCreateWithData(md, NULL);
            CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, NULL) : NULL;
            image_summary(nm, "i0", im);
            mean_rgba(nm, "mean", im);
            if (im) CGImageRelease(im);
            if (s) CFRelease(s);
        }
        CFRelease(ap); if (d) CFRelease(d); CFRelease(md);
    }
    if (aimg) CGImageRelease(aimg);
    /* optimize color for sharing */
    CGImageRef pat2 = make_pattern(24, 18);
    for (int v = 0; v < 2; v++) {
        const char *nm = v ? "f84share_true" : "f84share_false";
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        CFMutableDictionaryRef ap = NULL;
        if (v) { ap = f84dict(); CFDictionarySetValue(ap, CFSTR("kCGImageDestinationOptimizeColorForSharing"), kCFBooleanTrue); }
        if (d && pat2) CGImageDestinationAddImage(d, pat2, ap);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 %s fin=%d", nm, ok ? 1 : 0);
        if (ok) f84pnginfo(nm, md);
        if (ap) CFRelease(ap); if (d) CFRelease(d); CFRelease(md);
    }
    if (pat2) CGImageRelease(pat2);
}
static CFMutableDictionaryRef f84subdict(const char *key, CFMutableDictionaryRef inner)
{
    CFMutableDictionaryRef o = f84dict();
    CFStringRef ks = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    CFDictionarySetValue(o, ks, inner);
    CFRelease(ks);
    return o;
}
static void f84_dest_gif_apng(void)
{
    CGImageRef a = make_pattern(8, 6), b = make_pattern(8, 6);
    /* GIF delays via AddImage props */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("com.compuserve.gif"), 2, NULL);
        CFMutableDictionaryRef g0 = f84dict(); f84setd(g0, CFSTR("DelayTime"), 0.5); f84setd(g0, CFSTR("UnclampedDelayTime"), 0.2);
        CFMutableDictionaryRef g1 = f84dict(); f84setd(g1, CFSTR("DelayTime"), 0.25);
        CFMutableDictionaryRef p0 = f84subdict("{GIF}", g0), p1 = f84subdict("{GIF}", g1);
        if (d && a && b) { CGImageDestinationAddImage(d, a, p0); CGImageDestinationAddImage(d, b, p1); }
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84gif_delays fin=%d", ok ? 1 : 0);
        if (ok) f84gifinfo("f84gif_delays", md);
        CFRelease(g0); CFRelease(g1); CFRelease(p0); CFRelease(p1);
        if (d) CFRelease(d); CFRelease(md);
    }
    /* GIF loop via SetProperties only */
    int loops[3] = {0, 1, 5};
    const char *lnm[3] = {"f84gif_loop0", "f84gif_loop1", "f84gif_loop5"};
    for (int i = 0; i < 3; i++) {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("com.compuserve.gif"), 2, NULL);
        CFMutableDictionaryRef gg = f84dict(); f84seti(gg, CFSTR("LoopCount"), loops[i]);
        CFMutableDictionaryRef sp = f84subdict("{GIF}", gg);
        if (d) CGImageDestinationSetProperties(d, sp);
        if (d && a && b) { CGImageDestinationAddImage(d, a, NULL); CGImageDestinationAddImage(d, b, NULL); }
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 %s fin=%d", lnm[i], ok ? 1 : 0);
        if (ok) f84gifinfo(lnm[i], md);
        CFRelease(gg); CFRelease(sp);
        if (d) CFRelease(d); CFRelease(md);
    }
    /* GIF loop via AddImage props (host ignores) */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("com.compuserve.gif"), 2, NULL);
        CFMutableDictionaryRef gg = f84dict(); f84seti(gg, CFSTR("LoopCount"), 5);
        CFMutableDictionaryRef p0 = f84subdict("{GIF}", gg);
        if (d && a && b) { CGImageDestinationAddImage(d, a, p0); CGImageDestinationAddImage(d, b, NULL); }
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84gif_loopadd fin=%d", ok ? 1 : 0);
        if (ok) f84gifinfo("f84gif_loopadd", md);
        CFRelease(gg); CFRelease(p0);
        if (d) CFRelease(d); CFRelease(md);
    }
    /* APNG plain / delay-via-addprops / loop-via-setprops */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 2, NULL);
        if (d && a && b) { CGImageDestinationAddImage(d, a, NULL); CGImageDestinationAddImage(d, b, NULL); }
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84apng_plain fin=%d", ok ? 1 : 0);
        if (ok) f84pnginfo("f84apng_plain", md);
        if (d) CFRelease(d); CFRelease(md);
    }
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 2, NULL);
        CFMutableDictionaryRef pp = f84dict(); f84setd(pp, CFSTR("DelayTime"), 0.4);
        CFMutableDictionaryRef p0 = f84subdict("{PNG}", pp);
        if (d && a && b) { CGImageDestinationAddImage(d, a, p0); CGImageDestinationAddImage(d, b, NULL); }
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84apng_delay fin=%d", ok ? 1 : 0);
        if (ok) f84pnginfo("f84apng_delay", md);
        CFRelease(pp); CFRelease(p0);
        if (d) CFRelease(d); CFRelease(md);
    }
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 2, NULL);
        CFMutableDictionaryRef pp = f84dict(); f84seti(pp, CFSTR("LoopCount"), 3);
        CFMutableDictionaryRef sp = f84subdict("{PNG}", pp);
        if (d) CGImageDestinationSetProperties(d, sp);
        if (d && a && b) { CGImageDestinationAddImage(d, a, NULL); CGImageDestinationAddImage(d, b, NULL); }
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84apng_loop fin=%d", ok ? 1 : 0);
        if (ok) f84pnginfo("f84apng_loop", md);
        CFRelease(pp); CFRelease(sp);
        if (d) CFRelease(d); CFRelease(md);
    }
    if (a) CGImageRelease(a);
    if (b) CGImageRelease(b);
}
static void f84_dest_count(void)
{
    struct { const char *nm; CFStringRef uti; size_t cnt; int nadd; } cases[5] = {
        {"f84count_png1add2", CFSTR("public.png"), 1, 2},
        {"f84count_png2add2", CFSTR("public.png"), 2, 2},
        {"f84count_png0add2", CFSTR("public.png"), 0, 2},
        {"f84count_jpg1add2", CFSTR("public.jpeg"), 1, 2},
        {"f84count_jpg2add2", CFSTR("public.jpeg"), 2, 2} };
    CGImageRef pat = make_pattern(8, 6);
    for (int i = 0; i < 5; i++) {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, cases[i].uti, cases[i].cnt, NULL);
        if (d && pat) for (int k = 0; k < cases[i].nadd; k++) CGImageDestinationAddImage(d, pat, NULL);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 %s fin=%d len0=%d", cases[i].nm, ok ? 1 : 0, CFDataGetLength(md) == 0 ? 1 : 0);
        if (ok) {
            CGImageSourceRef s = CGImageSourceCreateWithData(md, NULL);
            emit("F84 %s reopen count=%zu", cases[i].nm, s ? CGImageSourceGetCount(s) : 0);
            if (s) CFRelease(s);
        }
        if (d) CFRelease(d);
        CFRelease(md);
    }
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 2, NULL);
        BOOL f1 = NO, f2 = NO;
        if (d && pat) { CGImageDestinationAddImage(d, pat, NULL); f1 = CGImageDestinationFinalize(d);
            CGImageDestinationAddImage(d, pat, NULL); f2 = CGImageDestinationFinalize(d); }
        emit("F84 f84count_addafterfin f1=%d f2=%d len0=%d", f1 ? 1 : 0, f2 ? 1 : 0, CFDataGetLength(md) == 0 ? 1 : 0);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    if (pat) CGImageRelease(pat);
}
static void f84_dest_copy_meta(void)
{
    CGImageSourceRef jsrc = f84src(kFxJpegExifFull, kFxJpegExifFullLen);
    /* UTI mismatch */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        CFErrorRef err = NULL;
        BOOL ok = (d && jsrc) ? CGImageDestinationCopyImageSource(d, jsrc, NULL, &err) : NO;
        long code = err ? (long)CFErrorGetCode(err) : 9999;
        char dom[128] = "-";
        if (err) { CFStringRef ds = CFErrorGetDomain(err); if (ds) CFStringGetCString(ds, dom, sizeof dom, kCFStringEncodingUTF8); }
        emit("F84 f84copy_mismatch ok=%d code=%ld domain=%s len0=%d", ok ? 1 : 0, code, dom, CFDataGetLength(md) == 0 ? 1 : 0);
        if (err) CFRelease(err);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    /* match, no metadata: verbatim copy */
    {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        CFErrorRef err = NULL;
        BOOL ok = (d && jsrc) ? CGImageDestinationCopyImageSource(d, jsrc, NULL, &err) : NO;
        emit("F84 f84copy_match ok=%d len_eq_src=%d err=%s", ok ? 1 : 0,
             (long)CFDataGetLength(md) == (long)kFxJpegExifFullLen ? 1 : 0, err ? "obj" : "null");
        if (err) CFRelease(err);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    /* match with metadata object: transcode */
    {
        CGImageMetadataRef mdobj = jsrc ? CGImageSourceCopyMetadataAtIndex(jsrc, 0, NULL) : NULL;
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        CFMutableDictionaryRef o = f84dict();
        if (mdobj) CFDictionarySetValue(o, CFSTR("kCGImageDestinationMetadata"), mdobj);
        CFErrorRef err = NULL;
        BOOL ok = (d && jsrc) ? CGImageDestinationCopyImageSource(d, jsrc, o, &err) : NO;
        emit("F84 f84copy_metaobj ok=%d err=%s", ok ? 1 : 0, err ? "obj" : "null");
        if (ok) f84reopen("f84copy_metaobj", md);
        if (err) CFRelease(err);
        CFRelease(o);
        if (mdobj) CFRelease(mdobj);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    /* match with metadata dictionary: rejected */
    {
        CFDictionaryRef props = jsrc ? CGImageSourceCopyPropertiesAtIndex(jsrc, 0, NULL) : NULL;
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        CFMutableDictionaryRef o = f84dict();
        if (props) CFDictionarySetValue(o, CFSTR("kCGImageDestinationMetadata"), props);
        CFErrorRef err = NULL;
        BOOL ok = (d && jsrc) ? CGImageDestinationCopyImageSource(d, jsrc, o, &err) : NO;
        emit("F84 f84copy_metadict ok=%d len0=%d", ok ? 1 : 0, CFDataGetLength(md) == 0 ? 1 : 0);
        if (err) CFRelease(err);
        CFRelease(o);
        if (props) CFRelease(props);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    /* GIF copy */
    {
        CGImageSourceRef gsrc = f84src(kFxGif3, kFxGif3Len);
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("com.compuserve.gif"), 1, NULL);
        CFErrorRef err = NULL;
        BOOL ok = (d && gsrc) ? CGImageDestinationCopyImageSource(d, gsrc, NULL, &err) : NO;
        emit("F84 f84copy_gif ok=%d len_eq_src=%d", ok ? 1 : 0,
             (long)CFDataGetLength(md) == (long)kFxGif3Len ? 1 : 0);
        if (err) CFRelease(err);
        if (d) CFRelease(d);
        CFRelease(md);
        if (gsrc) CFRelease(gsrc);
    }
    /* AddImageAndMetadata to PNG */
    {
        CGImageMetadataRef mdobj = jsrc ? CGImageSourceCopyMetadataAtIndex(jsrc, 0, NULL) : NULL;
        CGImageRef pat = make_pattern(16, 10);
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        if (d && pat) CGImageDestinationAddImageAndMetadata(d, pat, mdobj, NULL);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84addmeta_png fin=%d", ok ? 1 : 0);
        if (ok) f84reopen("f84addmeta_png", md);
        if (pat) CGImageRelease(pat);
        if (mdobj) CFRelease(mdobj);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    /* destination auxiliary data accepted+ignored */
    {
        CGImageRef pat = make_pattern(8, 6);
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        CFMutableDictionaryRef ad = f84dict();
        CFDataRef dd = CFDataCreate(NULL, (const unsigned char *)"depthdepth", 10);
        CFDictionarySetValue(ad, CFSTR("kCGImageAuxiliaryDataInfoData"), dd);
        CFRelease(dd);
        if (d) CGImageDestinationAddAuxiliaryDataInfo(d, kCGImageAuxiliaryDataTypeDepth, ad);
        if (d && pat) CGImageDestinationAddImage(d, pat, NULL);
        BOOL ok = d ? CGImageDestinationFinalize(d) : NO;
        emit("F84 f84auxdata fin=%d", ok ? 1 : 0);
        if (ok) f84pnginfo("f84auxdata", md);
        CFRelease(ad);
        if (pat) CGImageRelease(pat);
        if (d) CFRelease(d);
        CFRelease(md);
    }
    if (jsrc) CFRelease(jsrc);
}

/* ---- animation ---- */
static int g_f84_calls;
static int g_f84_target;
static char g_f84_idx[512];
static void f84_anim_reset(int target)
{
    g_f84_calls = 0; g_f84_target = target; g_f84_idx[0] = 0;
}
static void f84_anim_pump(double seconds)
{
    double end = CFAbsoluteTimeGetCurrent() + seconds;
    while (g_f84_calls < g_f84_target && CFAbsoluteTimeGetCurrent() < end)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
}
static void f84_anim_case_data(const char *nm, CFDataRef data, CFDictionaryRef opts, int target, double pumpSecs)
{
    f84_anim_reset(target);
    __block int32_t rc = -1;
    if (data) {
        rc = CGAnimateImageDataWithBlock(data, opts,
            ^(size_t idx, CGImageRef img, bool *stop) {
                (void)img;
                g_f84_calls++;
                char e[32]; snprintf(e, sizeof e, "%s%zu", g_f84_idx[0] ? "," : "", idx);
                strncat(g_f84_idx, e, sizeof g_f84_idx - strlen(g_f84_idx) - 1);
                if (g_f84_calls >= g_f84_target) *stop = true;
            });
    }
    f84_anim_pump(pumpSecs);
    emit("F84 %s status=%d calls=%d idx=%s", nm, (int)rc, g_f84_calls, g_f84_idx[0] ? g_f84_idx : "-");
}
static void f84_animation(void)
{
    CFDataRef gif = CFDataCreate(NULL, kFxGif3, kFxGif3Len);
    CFDataRef apng = CFDataCreate(NULL, kFx84Apng2, kFx84Apng2Len);
    CFDataRef png = CFDataCreate(NULL, kFxPngDpi, kFxPngDpiLen);
    CFDataRef jpg = CFDataCreate(NULL, kFxJpegPlain, kFxJpegPlainLen);
    unsigned char junk[16] = {0};
    CFDataRef junkd = CFDataCreate(NULL, junk, 16);
    struct { long plays; const char *nm; int target; } lc[3] = {{1, "f84anim_gifloop1", 3}, {0, "f84anim_gifloop0", 3}, {2, "f84anim_gifloop2", 6}};
    for (int i = 0; i < 3; i++) {
        CFMutableDictionaryRef o = f84dict(); f84seti(o, kCGImageAnimationLoopCount, lc[i].plays);
        f84_anim_case_data(lc[i].nm, gif, o, lc[i].target, 2.0);
        CFRelease(o);
    }
    {
        CFMutableDictionaryRef o = f84dict(); f84seti(o, kCGImageAnimationLoopCount, 1);
        f84_anim_case_data("f84anim_apngloop1", apng, o, 4, 2.0);
        CFRelease(o);
    }
    {
        CFMutableDictionaryRef o = f84dict(); f84seti(o, kCGImageAnimationStartIndex, 99);
        f84_anim_case_data("f84anim_start99", gif, o, 2, 1.0);
        CFRelease(o);
    }
    {
        CFMutableDictionaryRef o = f84dict(); f84seti(o, kCGImageAnimationStartIndex, 5);
        f84_anim_case_data("f84anim_start5", gif, o, 4, 1.5);
        CFRelease(o);
    }
    f84_anim_case_data("f84anim_png", png, NULL, 1, 0.3);
    f84_anim_case_data("f84anim_jpeg", jpg, NULL, 1, 0.3);
    f84_anim_case_data("f84anim_junk", junkd, NULL, 1, 0.3);
    /* URL cases */
    {
        CFMutableDictionaryRef o = f84dict(); f84seti(o, kCGImageAnimationLoopCount, 1);
        CFURLRef miss = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/f84-no-such-anim.gif"), kCFURLPOSIXPathStyle, false);
        f84_anim_reset(1);
        __block int32_t rc = miss ? CGAnimateImageAtURLWithBlock(miss, o,
            ^(size_t idx, CGImageRef img, bool *stop) { (void)idx; (void)img; (void)stop; g_f84_calls++; }) : -1;
        f84_anim_pump(0.3);
        emit("F84 f84anim_urlmissing status=%d calls=%d", (int)rc, g_f84_calls);
        if (miss) CFRelease(miss);
        CFRelease(o);
    }
    {
        const char *path = "/tmp/f84anim.gif";
        FILE *f = fopen(path, "wb");
        if (f) { fwrite(kFxGif3, 1, kFxGif3Len, f); fclose(f); }
        CFStringRef pstr = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
        CFURLRef url = pstr ? CFURLCreateWithFileSystemPath(NULL, pstr, kCFURLPOSIXPathStyle, false) : NULL;
        CFMutableDictionaryRef o = f84dict(); f84seti(o, kCGImageAnimationLoopCount, 1);
        f84_anim_reset(3);
        __block int32_t rc = url ? CGAnimateImageAtURLWithBlock(url, o,
            ^(size_t idx, CGImageRef img, bool *stop) {
                (void)img;
                g_f84_calls++;
                char e[32]; snprintf(e, sizeof e, "%s%zu", g_f84_idx[0] ? "," : "", idx);
                strncat(g_f84_idx, e, sizeof g_f84_idx - strlen(g_f84_idx) - 1);
                if (g_f84_calls >= g_f84_target) *stop = true;
            }) : -1;
        f84_anim_pump(1.5);
        emit("F84 f84anim_urlgif status=%d calls=%d idx=%s", (int)rc, g_f84_calls, g_f84_idx[0] ? g_f84_idx : "-");
        if (url) CFRelease(url);
        if (pstr) CFRelease(pstr);
        CFRelease(o);
        unlink(path);
    }
    if (gif) CFRelease(gif);
    if (apng) CFRelease(apng);
    if (png) CFRelease(png);
    if (jpg) CFRelease(jpg);
    if (junkd) CFRelease(junkd);
}

int main(void)
{
    RUN_CASE("png_dpi", probe_fixture("fx_png_dpi", kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("jpeg_exif6", probe_fixture("fx_jpeg_exif6", kFxJpegExif6, kFxJpegExif6Len));
    RUN_CASE("jpeg_plain", probe_fixture("fx_jpeg_plain", kFxJpegPlain, kFxJpegPlainLen));
    RUN_CASE("gif3", probe_fixture("fx_gif3", kFxGif3, kFxGif3Len));
    RUN_CASE("png16", probe_fixture("fx_png16", kFxPng16, kFxPng16Len));
    RUN_CASE("png_alpha", probe_fixture("fx_png_alpha", kFxPngAlpha, kFxPngAlphaLen));
    RUN_CASE("gif_loop0", probe_fixture("fx_gif_loop0", kFxGifLoop0, kFxGifLoop0Len));
    RUN_CASE("inc_png", probe_incremental("inc_png", kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("inc_jpeg", probe_incremental("inc_jpeg", kFxJpegPlain, kFxJpegPlainLen));
    RUN_CASE("inc_png_1shot", probe_incremental_oneshot("inc_png_1shot", kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("inc_jpeg_1shot", probe_incremental_oneshot("inc_jpeg_1shot", kFxJpegPlain, kFxJpegPlainLen));
    RUN_CASE("thumb_png_dpi_4", probe_thumb("png_dpi", kFxPngDpi, kFxPngDpiLen, 4, 0));
    RUN_CASE("thumb_png_alpha_4", probe_thumb("png_alpha", kFxPngAlpha, kFxPngAlphaLen, 4, 0));
    RUN_CASE("thumb_png_dpi_100", probe_thumb("png_dpi", kFxPngDpi, kFxPngDpiLen, 100, 0));
    RUN_CASE("thumb_jpeg6_8", probe_thumb("jpeg6", kFxJpegExif6, kFxJpegExif6Len, 8, 0));
    RUN_CASE("thumb_jpeg6_8_t", probe_thumb("jpeg6", kFxJpegExif6, kFxJpegExif6Len, 8, 1));
    RUN_CASE("thumb_jpeg2_8_t", probe_thumb("jpeg2", kFxJpegO2, kFxJpegO2Len, 8, 1));
    RUN_CASE("thumb_jpeg3_8_t", probe_thumb("jpeg3", kFxJpegO3, kFxJpegO3Len, 8, 1));
    RUN_CASE("thumb_jpeg4_8_t", probe_thumb("jpeg4", kFxJpegO4, kFxJpegO4Len, 8, 1));
    RUN_CASE("thumb_jpeg5_8_t", probe_thumb("jpeg5", kFxJpegO5, kFxJpegO5Len, 8, 1));
    RUN_CASE("thumb_jpeg7_8_t", probe_thumb("jpeg7", kFxJpegO7, kFxJpegO7Len, 8, 1));
    RUN_CASE("thumb_jpeg8_8_t", probe_thumb("jpeg8", kFxJpegO8, kFxJpegO8Len, 8, 1));
    RUN_CASE("providers", {
        CFDataRef empty = CFDataCreate(NULL, (const UInt8 *)"", 0);
        probe_provider("empty", empty);
        CFRelease(empty);
        CFDataRef trunc = CFDataCreate(NULL, kFxPngDpi, 30);
        probe_provider("trunc", trunc);
        CFRelease(trunc);
        unsigned char junk = 0x42;
        CFDataRef j = CFDataCreate(NULL, &junk, 1);
        probe_provider("junk", j);
        CFRelease(j);
        CFMutableDataRef huge = CFDataCreateMutable(NULL, 0);
        unsigned char *hb = calloc(1 << 20, 1);
        memcpy(hb, "\x89PNG\r\n\x1a\n", 8);
        for (int i = 0; i < 4; i++) CFDataAppendBytes(huge, hb, 1 << 20);
        free(hb);
        probe_provider("huge", huge);
        CFRelease(huge);
    });
    RUN_CASE("dest_err", {
        CGImageDestinationRef d = CGImageDestinationCreateWithData(CFDataCreateMutable(NULL, 0), CFSTR("public.not-a-type"), 1, NULL);
        emit("F84 dest_err unk create=%s", d ? "obj" : "null");
        if (d) CFRelease(d);
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        BOOL f1 = d ? CGImageDestinationFinalize(d) : 0;
        BOOL f2 = d ? CGImageDestinationFinalize(d) : 0;
        emit("F84 dest_err empty fin1=%d fin2=%d len=%ld", f1 ? 1 : 0, f2 ? 1 : 0, (long)CFDataGetLength(md));
        if (d) CFRelease(d);
        CFRelease(md);
        md = CFDataCreateMutable(NULL, 0);
        d = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        CGImageRef pat = make_pattern(6, 4);
        if (d && pat) {
            CGImageDestinationAddImage(d, pat, NULL);
            BOOL g1 = CGImageDestinationFinalize(d);
            long len1 = (long)CFDataGetLength(md);
            BOOL g2 = CGImageDestinationFinalize(d);
            emit("F84 dest_err fin2 first=%d len1=%ld second=%d len2=%ld", g1 ? 1 : 0, len1, g2 ? 1 : 0, (long)CFDataGetLength(md));
        } else emit("F84 dest_err fin2 setup-nil");
        if (pat) CGImageRelease(pat);
        if (d) CFRelease(d);
        CFRelease(md);
        CFURLRef bad = CFURLCreateWithFileSystemPath(NULL, CFSTR("/nonexistent-f80-dir/x.png"), kCFURLPOSIXPathStyle, false);
        d = CGImageDestinationCreateWithURL(bad, CFSTR("public.png"), 1, NULL);
        emit("F84 dest_err badurl create=%s", d ? "obj" : "null");
        if (d) CFRelease(d);
        CFRelease(bad);
    });
    RUN_CASE("dest_png", {
        CFMutableDictionaryRef sp = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        double dpi = 144.0;
        CFNumberRef nv = CFNumberCreate(NULL, kCFNumberDoubleType, &dpi);
        CFDictionarySetValue(sp, CFSTR("DPIWidth"), nv);
        CFDictionarySetValue(sp, CFSTR("DPIHeight"), nv);
        CFRelease(nv);
        probe_dest("dest_png_setdpi", CFSTR("public.png"), sp, NULL, 0);
        probe_dest("dest_png_adddpi", CFSTR("public.png"), NULL, sp, 0);
        CFRelease(sp);
        CFMutableDictionaryRef ap = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        int orient = 6;
        nv = CFNumberCreate(NULL, kCFNumberIntType, &orient);
        CFDictionarySetValue(ap, CFSTR("Orientation"), nv);
        CFRelease(nv);
        probe_dest("dest_png_orient", CFSTR("public.png"), NULL, ap, 0);
        probe_dest("dest_png_setorient", CFSTR("public.png"), ap, NULL, 0);
        CFRelease(ap);
    });
    RUN_CASE("dest_gif2", {
        CFMutableDataRef gd = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef gdst = CGImageDestinationCreateWithData(gd, CFSTR("com.compuserve.gif"), 2, NULL);
        CGImageRef a = make_pattern(8, 6), b = make_pattern(5, 4);
        if (gdst && a && b) {
            CGImageDestinationAddImage(gdst, a, NULL);
            CGImageDestinationAddImage(gdst, b, NULL);
            BOOL ok = CGImageDestinationFinalize(gdst);
            emit("F84 dest_gif2 fin=%d", ok ? 1 : 0);
            CGImageSourceRef gs = ok ? CGImageSourceCreateWithData(gd, NULL) : NULL;
            if (gs) {
                emit("F84 dest_gif2 src count=%zu type-ok=%d status=%d", CGImageSourceGetCount(gs),
                     CGImageSourceGetType(gs) ? 1 : 0, (int)CGImageSourceGetStatus(gs));
                for (size_t gi = 0; gi < CGImageSourceGetCount(gs) && gi < 3; gi++) {
                    CFDictionaryRef gp = CGImageSourceCopyPropertiesAtIndex(gs, gi, NULL);
                    char gn[32]; snprintf(gn, sizeof gn, "gif2 p%zu", gi);
                    dump_props(gn, gp);
                    if (gp) CFRelease(gp);
                    CGImageRef gimg = CGImageSourceCreateImageAtIndex(gs, gi, NULL);
                    char gk[16]; snprintf(gk, sizeof gk, "i%zu", gi);
                    image_facts("dest_gif2", gk, gimg);
                    if (gimg) CGImageRelease(gimg);
                }
                CFRelease(gs);
            } else if (ok) emit("F84 dest_gif2 src nil");
        } else emit("F84 dest_gif2 setup-nil");
        if (a) CGImageRelease(a);
        if (b) CGImageRelease(b);
        if (gdst) CFRelease(gdst);
        CFRelease(gd);
    });
    RUN_CASE("dest_jpeg_empty", {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        emit("F84 dest_jpeg_empty create=%s", d ? "obj" : "null");
        if (d) emit("F84 dest_jpeg_empty fin=%d", CGImageDestinationFinalize(d) ? 1 : 0);
        if (d) CFRelease(d);
        CFRelease(md);
    });
    RUN_CASE("dest_jpeg_plain", {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef d = CGImageDestinationCreateWithData(md, CFSTR("public.jpeg"), 1, NULL);
        CGImageRef pat = make_pattern(24, 18);
        if (d && pat) {
            CGImageDestinationAddImage(d, pat, NULL);
            BOOL ok = CGImageDestinationFinalize(d);
            emit("F84 dest_jpeg_plain fin=%d len=%s", ok ? 1 : 0, ok ? "bytes" : "-");
        } else emit("F84 dest_jpeg_plain setup-nil");
        if (pat) CGImageRelease(pat);
        if (d) CFRelease(d);
        CFRelease(md);
    });
    RUN_CASE("dest_jpeg_q50", {
        CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        double quality = 0.5;
        CFNumberRef nv = CFNumberCreate(NULL, kCFNumberDoubleType, &quality);
        CFDictionarySetValue(q, CFSTR("kCGImageDestinationLossyCompressionQuality"), nv);
        CFRelease(nv);
        probe_dest("dest_jpeg_q50", CFSTR("public.jpeg"), NULL, q, 1);
        CFRelease(q);
    });
    RUN_CASE("dest_jpeg_def", probe_dest("dest_jpeg_def", CFSTR("public.jpeg"), NULL, NULL, 0));
    RUN_CASE("dest_jpeg_q25", {
        CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        double quality = 0.25;
        CFNumberRef nv = CFNumberCreate(NULL, kCFNumberDoubleType, &quality);
        CFDictionarySetValue(q, CFSTR("kCGImageDestinationLossyCompressionQuality"), nv);
        CFRelease(nv);
        probe_dest("dest_jpeg_q25", CFSTR("public.jpeg"), NULL, q, 1);
        CFRelease(q);
    });
    RUN_CASE("dest_jpeg_q100", {
        CFMutableDictionaryRef q = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        double quality = 1.0;
        CFNumberRef nv = CFNumberCreate(NULL, kCFNumberDoubleType, &quality);
        CFDictionarySetValue(q, CFSTR("kCGImageDestinationLossyCompressionQuality"), nv);
        CFRelease(nv);
        probe_dest("dest_jpeg_q100", CFSTR("public.jpeg"), NULL, q, 1);
        CFRelease(q);
    });
    RUN_CASE("dest_jpeg_orient", {
        CFMutableDictionaryRef op = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        int orient = 8;
        CFNumberRef on = CFNumberCreate(NULL, kCFNumberIntType, &orient);
        CFDictionarySetValue(op, CFSTR("Orientation"), on);
        CFRelease(on);
        probe_dest("dest_jpeg_orient", CFSTR("public.jpeg"), NULL, op, 0);
        CFRelease(op);
    });
    RUN_CASE("jpeg_sampling", {
        int qs[8] = {25, 50, 75, 80, 85, 90, 95, 100};
        for (int i = 0; i < 8; i++) jpeg_sampling(qs[i]);
    });
    RUN_CASE("png16_retest", {
        probe_16("png16", kFxPng16, kFxPng16Len);
        probe_16("png16g", kFxPng16Gray, kFxPng16GrayLen);
        probe_16("png16a", kFxPng16Rgba, kFxPng16RgbaLen);
    });
    RUN_CASE("png_meta", {
        probe_fixture("fx_png_gama", kFxPngGama, kFxPngGamaLen);
        probe_fixture("fx_png_srgb", kFxPngSrgb, kFxPngSrgbLen);
    });
    RUN_CASE("tiff_src", {
        probe_fixture("fx_tiff_le", kFxTiffLeRgb, kFxTiffLeRgbLen);
        probe_fixture("fx_tiff_be", kFxTiffBeGray, kFxTiffBeGrayLen);
    });
    RUN_CASE("bmp_src", probe_fixture("fx_bmp24", kFxBmp24, kFxBmp24Len));
    RUN_CASE("jpeg_exif_full", probe_fixture("fx_jpeg_exif_full", kFxJpegExifFull, kFxJpegExifFullLen));
    RUN_CASE("png_exif", probe_fixture("fx_png_exif", kFxPngExif, kFxPngExifLen));
    RUN_CASE("thumb2", {
        probe_thumb2("png_dpi", kFxPngDpi, kFxPngDpiLen, 0, 4, 0, 1);
        probe_thumb2("gif3", kFxGif3, kFxGif3Len, 1, 4, 0, 0);
        probe_thumb2("png_dpi", kFxPngDpi, kFxPngDpiLen, 5, 4, 0, 0);
    });
    RUN_CASE("inc_more", probe_incremental_many("inc_png_many", kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("src_options", probe_src_options(kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("typeids", probe_typeids());
    RUN_CASE("url_consumer", probe_url_and_consumer());
    RUN_CASE("inc_steps", probe_inc_steps(kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("gif_meta", gif_frame_info("gif_meta", kFxGif3, kFxGif3Len));
    RUN_CASE("gif_delays", gif_frame_info("gif_delays", kFxGifDelays, kFxGifDelaysLen));
    RUN_CASE("apng_meta", apng_meta(kFxApng, kFxApngLen));
    RUN_CASE("thumb_edge", {
        probe_thumb2("png_dpi", kFxPngDpi, kFxPngDpiLen, 0, 0, 0, 0);
        probe_thumb2("png_dpi", kFxPngDpi, kFxPngDpiLen, 5, 4, 0, 0);
        probe_thumb2("jpeg6", kFxJpegExif6, kFxJpegExif6Len, 0, 8, 0, 1);
    });
    RUN_CASE("dest_png_matrix", {
        probe_png_dest("dest_png_gray", make_gray_image(9, 7), 1);
        probe_png_dest("dest_png_indexed", make_indexed_image(9, 7), 1);
    });
    RUN_CASE("dest_matrix", {
        probe_dest_rt("dest_tiff", CFSTR("public.tiff"));
        probe_dest_rt("dest_bmp", CFSTR("com.microsoft.bmp"));
    });
    RUN_CASE("prov_direct", probe_direct_provider(kFxPngDpi, kFxPngDpiLen));
    RUN_CASE("f84_fixtures", f84_fixtures());
    RUN_CASE("f84_source_breadth", f84_source_breadth());
    RUN_CASE("f84_metadata", f84_metadata());
    RUN_CASE("f84_dest_maxpx", f84_dest_maxpx());
    RUN_CASE("f84_dest_thumb_bg_share", f84_dest_thumb_bg_share());
    RUN_CASE("f84_dest_gif_apng", f84_dest_gif_apng());
    RUN_CASE("f84_dest_count", f84_dest_count());
    RUN_CASE("f84_dest_copy_meta", f84_dest_copy_meta());
    RUN_CASE("f84_animation", f84_animation());
    return 0;
}
