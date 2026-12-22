/* SPDX-License-Identifier: MPL-2.0 */
/* F165 survey: property dictionaries for the decoders ImageIO implements
   (PNG/JPEG/GIF/TIFF/BMP), source options (type hint, cache, thumbnails,
   subsample), incremental sources, multi-image counts, CGImageMetadata XMP
   roundtrip and destination metadata embedding. Same source on host Mac and
   guest; lines start "F165S ". */
#import <ImageIO/ImageIO.h>
#import <ImageIO/CGImageMetadata.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>

#define RUN_CASE(label, ...) do { \
    emit("MARK %s", label); \
    pid_t _p = fork(); \
    if (_p == 0) { dup2(1, 2); __VA_ARGS__; fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : 0); \
} while (0)

static void emit(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F165S ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void emitvar(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    printf("F165S var ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static unsigned long long fnv(const unsigned char *p, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ULL; }
    return h;
}

static CGImageRef mkimg(unsigned w, unsigned h, int spp, CGColorSpaceRef cs, CGImageAlphaInfo alpha, const unsigned char *buf)
{
    CFDataRef cf = CFDataCreate(NULL, buf, (size_t)w * h * spp);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(cf);
    CFRelease(cf);
    CGImageRef im = CGImageCreate(w, h, 8, spp * 8, w * spp, cs, alpha, dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    return im;
}

static CFDataRef enc_data(CGImageRef im, CFStringRef type, CFDictionaryRef props)
{
    if (!im) return NULL;
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, type, 1, NULL);
    if (!dst) { CFRelease(out); return NULL; }
    CGImageDestinationAddImage(dst, im, props);
    BOOL ok = CGImageDestinationFinalize(dst);
    CFRelease(dst);
    if (!ok) { CFRelease(out); return NULL; }
    return out;
}

static CFStringRef const PNGT = CFSTR("public.png");
static CFStringRef const JPGT = CFSTR("public.jpeg");
static CFStringRef const GIFT = CFSTR("com.compuserve.gif");
static CFStringRef const TIFFT = CFSTR("public.tiff");

static void fmt_value(CFTypeRef v, char *buf, size_t n)
{
    if (!v) { snprintf(buf, n, "null"); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFNumberGetTypeID()) {
        double d = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d);
        snprintf(buf, n, "%.6g", d);
    } else if (t == CFStringGetTypeID()) {
        char s[200] = "?";
        CFStringGetCString((CFStringRef)v, s, sizeof s, kCFStringEncodingUTF8);
        snprintf(buf, n, "'%s'", s);
    } else if (t == CFBooleanGetTypeID()) {
        snprintf(buf, n, "%d", CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    } else if (t == CFArrayGetTypeID()) {
        snprintf(buf, n, "arr[%ld]", (long)CFArrayGetCount((CFArrayRef)v));
    } else if (t == CFDictionaryGetTypeID()) {
        snprintf(buf, n, "dict[%ld]", (long)CFDictionaryGetCount((CFDictionaryRef)v));
    } else if (t == CFDataGetTypeID()) {
        snprintf(buf, n, "data[%ld]", (long)CFDataGetLength((CFDataRef)v));
    } else {
        snprintf(buf, n, "type%lu", (unsigned long)t);
    }
}

/* Property keys pinned by name; the same table is probed in every
   dictionary, absent keys are skipped. */
static void dump_dict(const char *label, const char *tag, CFDictionaryRef d)
{
typedef struct { const char *name; CFStringRef key; } pkey;
const pkey prop_keys[] = {
    {"PixelWidth", kCGImagePropertyPixelWidth}, {"PixelHeight", kCGImagePropertyPixelHeight},
    {"PixelFormat", kCGImagePropertyPixelFormat}, {"ColorModel", kCGImagePropertyColorModel},
    {"ProfileName", kCGImagePropertyProfileName}, {"Depth", kCGImagePropertyDepth},
    {"HasAlpha", kCGImagePropertyHasAlpha}, {"IsIndexed", kCGImagePropertyIsIndexed},
    {"Orientation", kCGImagePropertyOrientation},
    {"DPIWidth", kCGImagePropertyDPIWidth}, {"DPIHeight", kCGImagePropertyDPIHeight},
    {"NamedColorSpace", kCGImagePropertyNamedColorSpace},
    {"Gamma", kCGImagePropertyPNGGamma}, {"InterlaceType", kCGImagePropertyPNGInterlaceType},
    {"sRGBIntent", kCGImagePropertyPNGsRGBIntent}, {"Chromaticities", kCGImagePropertyPNGChromaticities},
    {"XPixelsPerMeter", kCGImagePropertyPNGXPixelsPerMeter}, {"YPixelsPerMeter", kCGImagePropertyPNGYPixelsPerMeter},
    {"LoopCount", kCGImagePropertyGIFLoopCount}, {"DelayTime", kCGImagePropertyGIFDelayTime},
    {"UnclampedDelayTime", kCGImagePropertyGIFUnclampedDelayTime},
    {"JFIFVersion", kCGImagePropertyJFIFVersion}, {"JFIFXDensity", kCGImagePropertyJFIFXDensity},
    {"JFIFYDensity", kCGImagePropertyJFIFYDensity}, {"JFIFDensityUnit", kCGImagePropertyJFIFDensityUnit},
    {"TIFFXResolution", kCGImagePropertyTIFFXResolution}, {"TIFFYResolution", kCGImagePropertyTIFFYResolution},
    {"ResolutionUnit", kCGImagePropertyTIFFResolutionUnit},
    {"Compression", kCGImagePropertyTIFFCompression},
    {"PhotometricInterpretation", kCGImagePropertyTIFFPhotometricInterpretation},
    {"ImageDescription", kCGImagePropertyTIFFImageDescription},
    {"Make", kCGImagePropertyTIFFMake}, {"Model", kCGImagePropertyTIFFModel},
    {"Software", kCGImagePropertyTIFFSoftware}, {"Artist", kCGImagePropertyTIFFArtist},
    {"Copyright", kCGImagePropertyTIFFCopyright},
    {"ExifColorSpace", kCGImagePropertyExifColorSpace},
    {"PixelXDimension", kCGImagePropertyExifPixelXDimension},
    {"PixelYDimension", kCGImagePropertyExifPixelYDimension},
    {"ExposureTime", kCGImagePropertyExifExposureTime},
    {"FNumber", kCGImagePropertyExifFNumber},
    {"ISOEquivalent", kCGImagePropertyExifISOSpeedRatings},
    {"ExifVersion", kCGImagePropertyExifVersion},
    {"DateTimeOriginal", kCGImagePropertyExifDateTimeOriginal},
    {"UserComment", kCGImagePropertyExifUserComment},
    {"FocalLength", kCGImagePropertyExifFocalLength},
    {"WhiteBalance", kCGImagePropertyExifWhiteBalance},
    {"MeteringMode", kCGImagePropertyExifMeteringMode},
    {"GPSVersion", kCGImagePropertyGPSVersion},
    {"LatitudeRef", kCGImagePropertyGPSLatitudeRef}, {"Latitude", kCGImagePropertyGPSLatitude},
    {"LongitudeRef", kCGImagePropertyGPSLongitudeRef}, {"Longitude", kCGImagePropertyGPSLongitude},
    {"AltitudeRef", kCGImagePropertyGPSAltitudeRef}, {"Altitude", kCGImagePropertyGPSAltitude},
    {"GPSTimeStamp", kCGImagePropertyGPSTimeStamp},
    {"ObjectName", kCGImagePropertyIPTCObjectName},
    {"Byline", kCGImagePropertyIPTCByline},
    {"CopyrightNotice", kCGImagePropertyIPTCCopyrightNotice},
    {"CaptionAbstract", kCGImagePropertyIPTCCaptionAbstract},
    {NULL, NULL},
};

    if (!d) { emit("%s.%s null", label, tag); return; }
    emit("%s.%s n=%ld", label, tag, (long)CFDictionaryGetCount(d));
    for (int i = 0; prop_keys[i].name; i++) {
        CFTypeRef v = CFDictionaryGetValue(d, prop_keys[i].key);
        if (!v) continue;
        char vs[220];
        fmt_value(v, vs, sizeof vs);
        emit("%s.%s %s=%s", label, tag, prop_keys[i].name, vs);
    }
}

static void dump_props(const char *label, CGImageSourceRef s, size_t idx, const char *tag)
{
    CFDictionaryRef p = CGImageSourceCopyPropertiesAtIndex(s, idx, NULL);
    if (!p) { emit("%s.%s props=null", label, tag); return; }
    dump_dict(label, tag, p);
    struct { const char *n; CFStringRef k; } subs[] = {
        {"png", kCGImagePropertyPNGDictionary}, {"tiff", kCGImagePropertyTIFFDictionary},
        {"jpeg", kCGImagePropertyJFIFDictionary}, {"gif", kCGImagePropertyGIFDictionary},
        {"exif", kCGImagePropertyExifDictionary}, {"gps", kCGImagePropertyGPSDictionary},
        {"iptc", kCGImagePropertyIPTCDictionary}, {"exifaux", kCGImagePropertyExifAuxDictionary},
        {"8bim", kCGImageProperty8BIMDictionary},
    };
    for (size_t i = 0; i < sizeof subs / sizeof subs[0]; i++) {
        CFDictionaryRef sub = (CFDictionaryRef)CFDictionaryGetValue(p, subs[i].k);
        if (!sub) continue;
        char t[64];
        snprintf(t, sizeof t, "%s.%s", tag, subs[i].n);
        dump_dict(label, t, sub);
    }
    CFRelease(p);
}

static void dump_image(const char *label, CGImageRef im, int rawGate)
{
    if (!im) { emit("%s img=null", label); return; }
    CGDataProviderRef dp = CGImageGetDataProvider(im);
    CFDataRef d = dp ? CGDataProviderCopyData(dp) : NULL;
    int hashed = 0;
    unsigned long long h = 0;
    long len = -1;
    if (d) {
        len = (long)CFDataGetLength(d);
        h = fnv(CFDataGetBytePtr(d), (size_t)len);
        hashed = 1;
        CFRelease(d);
    }
    CGColorSpaceRef cs = CGImageGetColorSpace(im);
    char cname[128] = "-";
    int model = cs ? (int)CGColorSpaceGetModel(cs) : -1;
    if (cs) {
        CFStringRef n = CGColorSpaceCopyName(cs);
        if (n) { CFStringGetCString(n, cname, sizeof cname, kCFStringEncodingUTF8); CFRelease(n); }
    }
    char buf[400];
    snprintf(buf, sizeof buf, "%s img=%zux%zu bpc=%zu bpp=%zu alpha=%u model=%d cs=%s datalen=%ld",
             label, CGImageGetWidth(im), CGImageGetHeight(im), CGImageGetBitsPerComponent(im),
             CGImageGetBitsPerPixel(im), (unsigned)CGImageGetAlphaInfo(im), model, cname, len);
    if (hashed && !rawGate) { emit("%s", buf); emitvar("%s rawhash=%016llx", buf, h); }
    else if (hashed) emit("%s rawhash=%016llx", buf, h);
    else emit("%s", buf);
}

static void dump_type(const char *label, CGImageSourceRef s)
{
    CFStringRef t = s ? CGImageSourceGetType(s) : NULL;
    char b[128] = "-";
    if (t) CFStringGetCString(t, b, sizeof b, kCFStringEncodingUTF8);
    emit("%s type=%s count=%zu status=%d", label, b, s ? CGImageSourceGetCount(s) : 0,
         s ? (int)CGImageSourceGetStatus(s) : 99);
}

/* ---------- constants ---------- */
static void dump_consts(void)
{
typedef struct { const char *name; CFStringRef val; } ckey;
#define CK(n) {#n, n}
const ckey consts[] = {
    CK(kCGImagePropertyPNGDictionary), CK(kCGImagePropertyTIFFDictionary),
    CK(kCGImagePropertyJFIFDictionary), CK(kCGImagePropertyGIFDictionary),
    CK(kCGImagePropertyExifDictionary), CK(kCGImagePropertyGPSDictionary),
    CK(kCGImagePropertyIPTCDictionary), CK(kCGImageProperty8BIMDictionary),
    CK(kCGImagePropertyExifAuxDictionary),
    CK(kCGImagePropertyPixelWidth), CK(kCGImagePropertyPixelHeight),
    CK(kCGImagePropertyDepth), CK(kCGImagePropertyColorModel),
    CK(kCGImagePropertyHasAlpha), CK(kCGImagePropertyProfileName),
    CK(kCGImagePropertyIsIndexed), CK(kCGImagePropertyOrientation),
    CK(kCGImagePropertyDPIWidth), CK(kCGImagePropertyDPIHeight),
    CK(kCGImagePropertyColorModelRGB), CK(kCGImagePropertyColorModelGray),
    CK(kCGImagePropertyColorModelCMYK), CK(kCGImagePropertyColorModelLab),
    CK(kCGImagePropertyPNGGamma), CK(kCGImagePropertyPNGInterlaceType),
    CK(kCGImagePropertyPNGsRGBIntent), CK(kCGImagePropertyPNGChromaticities),
    CK(kCGImagePropertyPNGXPixelsPerMeter), CK(kCGImagePropertyPNGYPixelsPerMeter),
    CK(kCGImagePropertyGIFLoopCount), CK(kCGImagePropertyGIFDelayTime),
    CK(kCGImagePropertyGIFUnclampedDelayTime),
    CK(kCGImagePropertyJFIFVersion), CK(kCGImagePropertyJFIFXDensity),
    CK(kCGImagePropertyJFIFYDensity), CK(kCGImagePropertyJFIFDensityUnit),
    CK(kCGImagePropertyTIFFXResolution), CK(kCGImagePropertyTIFFYResolution),
    CK(kCGImagePropertyTIFFResolutionUnit), CK(kCGImagePropertyTIFFCompression),
    CK(kCGImagePropertyTIFFPhotometricInterpretation),
    CK(kCGImagePropertyTIFFMake), CK(kCGImagePropertyTIFFModel),
    CK(kCGImagePropertyTIFFSoftware), CK(kCGImagePropertyTIFFArtist),
    CK(kCGImagePropertyTIFFCopyright),
    CK(kCGImagePropertyExifColorSpace), CK(kCGImagePropertyExifPixelXDimension),
    CK(kCGImagePropertyExifPixelYDimension), CK(kCGImagePropertyExifExposureTime),
    CK(kCGImagePropertyExifFNumber), CK(kCGImagePropertyExifISOSpeedRatings),
    CK(kCGImagePropertyExifVersion), CK(kCGImagePropertyExifDateTimeOriginal),
    CK(kCGImagePropertyExifUserComment), CK(kCGImagePropertyExifFocalLength),
    CK(kCGImagePropertyExifWhiteBalance), CK(kCGImagePropertyExifMeteringMode),
    CK(kCGImagePropertyGPSVersion), CK(kCGImagePropertyGPSLatitudeRef),
    CK(kCGImagePropertyGPSLatitude), CK(kCGImagePropertyGPSLongitudeRef),
    CK(kCGImagePropertyGPSLongitude), CK(kCGImagePropertyGPSAltitudeRef),
    CK(kCGImagePropertyGPSAltitude), CK(kCGImagePropertyGPSTimeStamp),
    CK(kCGImagePropertyIPTCObjectName), CK(kCGImagePropertyIPTCByline),
    CK(kCGImagePropertyIPTCCopyrightNotice), CK(kCGImagePropertyIPTCCaptionAbstract),
    CK(kCGImageSourceTypeIdentifierHint), CK(kCGImageSourceShouldCache),
    CK(kCGImageSourceShouldAllowFloat), CK(kCGImageSourceCreateThumbnailFromImageIfAbsent),
    CK(kCGImageSourceCreateThumbnailFromImageAlways), CK(kCGImageSourceThumbnailMaxPixelSize),
    CK(kCGImageSourceCreateThumbnailWithTransform), CK(kCGImageSourceShouldCacheImmediately),
    CK(kCGImageSourceSubsampleFactor),
    CK(kCGImageDestinationLossyCompressionQuality), CK(kCGImageDestinationBackgroundColor),
    CK(kCGImageDestinationImageMaxPixelSize), CK(kCGImageDestinationEmbedThumbnail),
    CK(kCGImageDestinationOptimizeColorForSharing), CK(kCGImageDestinationMetadata),
    CK(kCGImageDestinationMergeMetadata), CK(kCGImageDestinationDateTime),
    CK(kCGImageDestinationOrientation), CK(kCGImageMetadataShouldExcludeXMP),
    CK(kCGImageMetadataShouldExcludeGPS),
    CK(kCGImageMetadataNamespaceExif), CK(kCGImageMetadataNamespaceExifAux),
    CK(kCGImageMetadataNamespaceExifEX), CK(kCGImageMetadataNamespaceDublinCore),
    CK(kCGImageMetadataNamespaceIPTCCore), CK(kCGImageMetadataNamespaceIPTCExtension),
    CK(kCGImageMetadataNamespacePhotoshop), CK(kCGImageMetadataNamespaceTIFF),
    CK(kCGImageMetadataNamespaceXMPBasic), CK(kCGImageMetadataNamespaceXMPRights),
    CK(kCGImageMetadataPrefixExif), CK(kCGImageMetadataPrefixExifAux),
    CK(kCGImageMetadataPrefixExifEX), CK(kCGImageMetadataPrefixDublinCore),
    CK(kCGImageMetadataPrefixIPTCCore), CK(kCGImageMetadataPrefixIPTCExtension),
    CK(kCGImageMetadataPrefixPhotoshop), CK(kCGImageMetadataPrefixTIFF),
    CK(kCGImageMetadataPrefixXMPBasic), CK(kCGImageMetadataPrefixXMPRights),
    CK(kCGImageMetadataEnumerateRecursively), CK(kCFErrorDomainCGImageMetadata),
    {NULL, NULL},
};

    for (int i = 0; consts[i].name; i++) {
        char b[200] = "-";
        if (consts[i].val) CFStringGetCString(consts[i].val, b, sizeof b, kCFStringEncodingUTF8);
        emit("CONST %s=%s", consts[i].name, b);
    }
}

/* ---------- decode ---------- */
static void dec_case(const char *label, CGImageRef im, CFStringRef type, int rawGate)
{
    CFDataRef d = enc_data(im, type, NULL);
    if (!d) { emit("%s enc=fail", label); return; }
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    dump_type(label, s);
    if (s) {
        dump_props(label, s, 0, "p0");
        CGImageRef di = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        dump_image(label, di, rawGate);
        if (di) CGImageRelease(di);
        CFDictionaryRef fp = CGImageSourceCopyProperties(s, NULL);
        dump_dict(label, "file", fp);
        if (fp) CFRelease(fp);
        CFRelease(s);
    }
    CFRelease(d);
}

/* ---------- BMP fixtures ---------- */
static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }

static CFDataRef make_bmp(unsigned w, unsigned h, int bpp, int topdown, const unsigned char *pixels, unsigned rowsBytes)
{
    unsigned pal = bpp == 8 ? 256 * 4 : 0;
    unsigned off = 14 + 40 + pal;
    unsigned img = rowsBytes * h;
    unsigned char *b = calloc(1, off + img);
    if (!b) return NULL;
    b[0] = 'B'; b[1] = 'M';
    put32(b + 2, off + img);
    put32(b + 10, off);
    put32(b + 14, 40);
    put32(b + 18, w);
    put32(b + 22, topdown ? (unsigned)-(int)h : h);
    put16(b + 26, 1);
    put16(b + 28, (unsigned)bpp);
    put32(b + 30, 0);
    put32(b + 34, img);
    put32(b + 38, 2835);
    put32(b + 42, 2835);
    put32(b + 46, pal ? 256 : 0);
    if (bpp == 8) {
        for (int i = 0; i < 256; i++) {
            b[54 + i * 4] = (unsigned char)i;
            b[54 + i * 4 + 1] = (unsigned char)(255 - i);
            b[54 + i * 4 + 2] = (unsigned char)(i / 2);
        }
    }
    memcpy(b + off, pixels, img);
    CFDataRef d = CFDataCreate(NULL, b, off + img);
    free(b);
    return d;
}

static void bmp_case(const char *label, CFDataRef d)
{
    if (!d) { emit("%s bmp=nodata", label); return; }
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    dump_type(label, s);
    if (s) {
        dump_props(label, s, 0, "p0");
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        dump_image(label, im, 1);
        if (im) CGImageRelease(im);
        CFRelease(s);
    }
    CFRelease(d);
}

/* ---------- source options ---------- */
static CFDictionaryRef sub_props(CFStringRef key, CFTypeRef val)
{
    CFStringRef keys[1] = {key};
    CFTypeRef vals[1] = {val};
    return CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 1,
                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

static CFDictionaryRef thumb_props(CFTypeRef always, CFNumberRef maxPixel, CFTypeRef transform)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (always) CFDictionarySetValue(d, kCGImageSourceCreateThumbnailFromImageAlways, always);
    if (maxPixel) CFDictionarySetValue(d, kCGImageSourceThumbnailMaxPixelSize, maxPixel);
    if (transform) CFDictionarySetValue(d, kCGImageSourceCreateThumbnailWithTransform, transform);
    return d;
}

static CGImageSourceRef src_png(unsigned char *buf, unsigned w, unsigned h, int spp, CGColorSpaceRef cs, CGImageAlphaInfo alpha)
{
    CGImageRef im = mkimg(w, h, spp, cs, alpha, buf);
    CFDataRef d = enc_data(im, PNGT, NULL);
    CGImageSourceRef s = d ? CGImageSourceCreateWithData(d, NULL) : NULL;
    if (d) CFRelease(d);
    if (im) CGImageRelease(im);
    return s;
}

static void hint_case(const char *label, CFDataRef d, CFStringRef hint)
{
    CFDictionaryRef o = hint ? sub_props(kCGImageSourceTypeIdentifierHint, hint) : NULL;
    CGImageSourceRef s = d ? CGImageSourceCreateWithData(d, o) : NULL;
    dump_type(label, s);
    if (s) {
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        dump_image(label, im, 1);
        if (im) CGImageRelease(im);
        CFRelease(s);
    }
    if (o) CFRelease(o);
}

static void opt_image(const char *label, CGImageSourceRef s, CFDictionaryRef opts, int rawGate)
{
    CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, 0, opts) : NULL;
    dump_image(label, im, rawGate);
    if (im) CGImageRelease(im);
}

static void opts_cases(void)
{
    unsigned char rbuf[8 * 6 * 3], rbuf2[8 * 6 * 3];
    for (size_t i = 0; i < sizeof rbuf; i++) rbuf[i] = (unsigned char)(i * 37 + 11);
    for (size_t i = 0; i < sizeof rbuf2; i++) rbuf2[i] = (unsigned char)(i * 11 + 3);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGImageSourceRef s = src_png(rbuf, 8, 6, 3, rgb, kCGImageAlphaNone);

    opt_image("OPT.none", s, NULL, 1);
    CFDictionaryRef o1 = sub_props(kCGImageSourceShouldCache, kCFBooleanTrue);
    opt_image("OPT.cache1", s, o1, 1); CFRelease(o1);
    CFDictionaryRef o2 = sub_props(kCGImageSourceShouldCache, kCFBooleanFalse);
    opt_image("OPT.cache0", s, o2, 1); CFRelease(o2);
    CFDictionaryRef o3 = sub_props(kCGImageSourceShouldAllowFloat, kCFBooleanTrue);
    opt_image("OPT.float", s, o3, 1); CFRelease(o3);
    CFDictionaryRef o4 = sub_props(kCGImageSourceShouldCacheImmediately, kCFBooleanTrue);
    opt_image("OPT.imm", s, o4, 1); CFRelease(o4);

    /* type hint: correct, wrong */
    {
        CGImageRef im = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, rbuf);
        CFDataRef pd = enc_data(im, PNGT, NULL);
        hint_case("OPT.hint.ok", pd, CFSTR("public.png"));
        hint_case("OPT.hint.wrong", pd, CFSTR("public.jpeg"));
        hint_case("OPT.hint.none", pd, NULL);
        if (pd) CFRelease(pd);
        if (im) CGImageRelease(im);
    }

    /* thumbnails */
    CGImageSourceRef st = src_png(rbuf, 8, 6, 3, rgb, kCGImageAlphaNone);
    CFDictionaryRef t1 = thumb_props(kCFBooleanTrue, NULL, NULL);
    CGImageRef th1 = st ? CGImageSourceCreateThumbnailAtIndex(st, 0, t1) : NULL;
    dump_image("OPT.thumb.always", th1, 1);
    if (th1) CGImageRelease(th1);
    if (t1) CFRelease(t1);
    CFDictionaryRef t2 = thumb_props(NULL, NULL, NULL);
    CGImageRef th2 = st ? CGImageSourceCreateThumbnailAtIndex(st, 0, t2) : NULL;
    dump_image("OPT.thumb.none", th2, 1);
    if (th2) CGImageRelease(th2);
    if (t2) CFRelease(t2);
    CFNumberRef mx = CFNumberCreate(NULL, kCFNumberIntType, &(int){4});
    CFDictionaryRef t3 = thumb_props(kCFBooleanTrue, mx, NULL);
    CGImageRef th3 = st ? CGImageSourceCreateThumbnailAtIndex(st, 0, t3) : NULL;
    dump_image("OPT.thumb.max4", th3, 0);
    if (th3) CGImageRelease(th3);
    if (t3) CFRelease(t3);
    CFNumberRef mx64 = CFNumberCreate(NULL, kCFNumberIntType, &(int){64});
    CFDictionaryRef t4 = thumb_props(kCFBooleanTrue, mx64, NULL);
    CGImageRef th4 = st ? CGImageSourceCreateThumbnailAtIndex(st, 0, t4) : NULL;
    dump_image("OPT.thumb.max64", th4, 1);
    if (th4) CGImageRelease(th4);
    if (t4) CFRelease(t4);
    CFDictionaryRef t5 = thumb_props(NULL, mx64, kCFBooleanTrue);
    CGImageRef th5 = st ? CGImageSourceCreateThumbnailAtIndex(st, 0, t5) : NULL;
    dump_image("OPT.thumb.transform", th5, 1);
    if (th5) CGImageRelease(th5);
    if (t5) CFRelease(t5);
    if (mx) CFRelease(mx);
    if (mx64) CFRelease(mx64);
    if (st) CFRelease(st);

    /* subsample */
    int factors[3] = {2, 3, 4};
    for (int i = 0; i < 3; i++) {
        CFNumberRef f = CFNumberCreate(NULL, kCFNumberIntType, &factors[i]);
        CFDictionaryRef so = sub_props(kCGImageSourceSubsampleFactor, f);
        char lab[32];
        snprintf(lab, sizeof lab, "OPT.sub%d", factors[i]);
        opt_image(lab, s, so, 0);
        if (so) CFRelease(so);
        if (f) CFRelease(f);
    }
    if (s) CFRelease(s);
    CGColorSpaceRelease(rgb);
}

/* Fixed host-encoded 8x6 RGB JPEG (b[i]=i*31+9): the incremental case decodes
   identical bytes on host and guest instead of each side encoding its own. */
static const unsigned char inc_jpeg[] = {
    0xff,0xd8,0xff,0xe0,0x00,0x10,0x4a,0x46,0x49,0x46,0x00,0x01,
    0x01,0x00,0x00,0x48,0x00,0x48,0x00,0x00,0xff,0xe1,0x00,0x40,
    0x45,0x78,0x69,0x66,0x00,0x00,0x4d,0x4d,0x00,0x2a,0x00,0x00,
    0x00,0x08,0x00,0x01,0x87,0x69,0x00,0x04,0x00,0x00,0x00,0x01,
    0x00,0x00,0x00,0x1a,0x00,0x00,0x00,0x00,0x00,0x02,0xa0,0x02,
    0x00,0x04,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x08,0xa0,0x03,
    0x00,0x04,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x06,0x00,0x00,
    0x00,0x00,0xff,0xc0,0x00,0x11,0x08,0x00,0x06,0x00,0x08,0x03,
    0x01,0x22,0x00,0x02,0x11,0x01,0x03,0x11,0x01,0xff,0xc4,0x00,
    0x1f,0x00,0x00,0x01,0x05,0x01,0x01,0x01,0x01,0x01,0x01,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x02,0x03,0x04,0x05,
    0x06,0x07,0x08,0x09,0x0a,0x0b,0xff,0xc4,0x00,0xb5,0x10,0x00,
    0x02,0x01,0x03,0x03,0x02,0x04,0x03,0x05,0x05,0x04,0x04,0x00,
    0x00,0x01,0x7d,0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,
    0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,
    0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,0x24,
    0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,
    0x26,0x27,0x28,0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,
    0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,0x56,
    0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,
    0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,
    0x87,0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,
    0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,
    0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,0xc6,
    0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,
    0xda,0xe1,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,
    0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa,0xff,0xc4,0x00,
    0x1f,0x01,0x00,0x03,0x01,0x01,0x01,0x01,0x01,0x01,0x01,0x01,
    0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x01,0x02,0x03,0x04,0x05,
    0x06,0x07,0x08,0x09,0x0a,0x0b,0xff,0xc4,0x00,0xb5,0x11,0x00,
    0x02,0x01,0x02,0x04,0x04,0x03,0x04,0x07,0x05,0x04,0x04,0x00,
    0x01,0x02,0x77,0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,
    0x06,0x12,0x41,0x51,0x07,0x61,0x71,0x13,0x22,0x32,0x81,0x08,
    0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,0x15,
    0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,
    0x19,0x1a,0x26,0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,
    0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x53,0x54,0x55,
    0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,
    0x85,0x86,0x87,0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,
    0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,
    0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,
    0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,
    0xd8,0xd9,0xda,0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,
    0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,0xf9,0xfa,0xff,0xdb,0x00,
    0x43,0x00,0x02,0x02,0x02,0x02,0x02,0x02,0x03,0x02,0x02,0x03,
    0x05,0x03,0x03,0x03,0x05,0x06,0x05,0x05,0x05,0x05,0x06,0x08,
    0x06,0x06,0x06,0x06,0x06,0x08,0x0a,0x08,0x08,0x08,0x08,0x08,
    0x08,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0a,0x0c,0x0c,0x0c,
    0x0c,0x0c,0x0c,0x0e,0x0e,0x0e,0x0e,0x0e,0x0f,0x0f,0x0f,0x0f,
    0x0f,0x0f,0x0f,0x0f,0x0f,0x0f,0xff,0xdb,0x00,0x43,0x01,0x02,
    0x02,0x02,0x04,0x04,0x04,0x07,0x04,0x04,0x07,0x10,0x0b,0x09,
    0x0b,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,
    0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,
    0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,
    0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,0x10,
    0x10,0x10,0x10,0xff,0xdd,0x00,0x04,0x00,0x01,0xff,0xda,0x00,
    0x0c,0x03,0x01,0x00,0x02,0x11,0x03,0x11,0x00,0x3f,0x00,0xa7,
    0x73,0x2d,0x96,0x9e,0x35,0x2d,0x3b,0x42,0x33,0x69,0x22,0xce,
    0xdb,0xc4,0x69,0x04,0x71,0x37,0x99,0x14,0x76,0x1e,0x0f,0xd4,
    0x21,0xd5,0xec,0x21,0x50,0xc4,0x1d,0xcc,0x93,0x3c,0x2e,0xc4,
    0x9c,0x0c,0x11,0x9d,0xb9,0x3e,0x27,0xff,0x00,0x0d,0x57,0xe2,
    0x6f,0x49,0x7f,0x31,0xfe,0x35,0xeb,0xba,0x8f,0xfc,0x85,0x75,
    0xaf,0xfa,0xf0,0xf8,0x9b,0xff,0x00,0xa4,0x56,0x75,0xf9,0xdd,
    0x5a,0xe7,0x18,0x99,0xe0,0x6a,0x46,0x9e,0x15,0xf2,0xa9,0x25,
    0x27,0xe6,0xdb,0x77,0x6d,0xbd,0x5b,0xd1,0x2d,0x7a,0x24,0xb6,
    0x47,0xce,0x62,0xb1,0x52,0x8d,0x7a,0xb1,0xb2,0x76,0x93,0x5a,
    0xc6,0x2f,0x6d,0x37,0x69,0xbf,0xf3,0x77,0x6f,0x56,0xd9,0xff,
    0xd9,
};
static const size_t inc_jpeg_len = sizeof inc_jpeg; /* 817 bytes */

/* ---------- incremental ---------- */
static void inc_case(const char *label, CFDataRef full)
{
    if (!full) { emit("%s inc=nodata", label); return; }
    long len = (long)CFDataGetLength(full);
    const unsigned char *p = CFDataGetBytePtr(full);
    CGImageSourceRef s = CGImageSourceCreateIncremental(NULL);
    if (!s) { emit("%s inc=null", label); return; }
    struct { long n; int final; } steps[] = { {64, 0}, {len / 2, 0}, {len, 0}, {len, 1} };
    for (int i = 0; i < 4; i++) {
        long n = steps[i].n > len ? len : steps[i].n;
        CFDataRef part = CFDataCreate(NULL, p, n);
        CGImageSourceUpdateData(s, part, steps[i].final ? true : false);
        CFRelease(part);
        emit("%s step%d n=%ld final=%d status=%d count=%zu", label, i, n, steps[i].final,
             (int)CGImageSourceGetStatus(s), CGImageSourceGetCount(s));
        CFDictionaryRef pr = CGImageSourceCopyPropertiesAtIndex(s, 0, NULL);
        dump_dict(label, "step", pr);
        if (pr) CFRelease(pr);
        CGImageRef im = CGImageSourceCreateImageAtIndex(s, 0, NULL);
        dump_image(label, im, 0);
        if (im) CGImageRelease(im);
    }
    emit("%s finalstatus=%d", label, (int)CGImageSourceGetStatus(s));
    CGImageSourceUpdateData(s, full, true);
    emit("%s finalagain=%d", label, (int)CGImageSourceGetStatus(s));
    CFRelease(s);
}

/* ---------- multi-image ---------- */
static void multi_gif(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    unsigned char b1[8 * 6 * 3], b2[8 * 6 * 3], b3[8 * 6 * 3];
    for (size_t i = 0; i < sizeof b1; i++) { b1[i] = (unsigned char)(i * 3); b2[i] = (unsigned char)(i * 5 + 40); b3[i] = (unsigned char)(i * 7 + 90); }
    CGImageRef i1 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b1);
    CGImageRef i2 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b2);
    CGImageRef i3 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b3);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, GIFT, 3, NULL);
    if (dst) {
        CGImageDestinationAddImage(dst, i1, NULL);
        CGImageDestinationAddImage(dst, i2, NULL);
        CGImageDestinationAddImage(dst, i3, NULL);
        BOOL ok = CGImageDestinationFinalize(dst);
        emit("MULTI.gif.enc ok=%d", ok ? 1 : 0);
        if (ok) {
            CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
            dump_type("MULTI.gif", s);
            for (size_t k = 0; k < 4; k++) {
                char lab[32]; snprintf(lab, sizeof lab, "MULTI.gif.i%zu", k);
                CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, k, NULL) : NULL;
                dump_image(lab, im, 1);
                if (im) CGImageRelease(im);
                if (s && k < 3) dump_props(lab, s, k, "p");
            }
            if (s) CFRelease(s);
        }
        CFRelease(dst);
    }
    CFRelease(out);
    CGImageRelease(i1); CGImageRelease(i2); CGImageRelease(i3);
    CGColorSpaceRelease(rgb);
}

static void multi_tiff(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    unsigned char b1[8 * 6 * 3], b2[4 * 3 * 3];
    for (size_t i = 0; i < sizeof b1; i++) b1[i] = (unsigned char)(i * 3);
    for (size_t i = 0; i < sizeof b2; i++) b2[i] = (unsigned char)(i * 5 + 7);
    CGImageRef i1 = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b1);
    CGImageRef i2 = mkimg(4, 3, 3, rgb, kCGImageAlphaNone, b2);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, TIFFT, 2, NULL);
    if (dst) {
        CGImageDestinationAddImage(dst, i1, NULL);
        CGImageDestinationAddImage(dst, i2, NULL);
        BOOL ok = CGImageDestinationFinalize(dst);
        emit("MULTI.tiff.enc ok=%d", ok ? 1 : 0);
        if (ok) {
            CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
            dump_type("MULTI.tiff", s);
            for (size_t k = 0; k < 4; k++) {
                char lab[32]; snprintf(lab, sizeof lab, "MULTI.tiff.i%zu", k);
                CGImageRef im = s ? CGImageSourceCreateImageAtIndex(s, k, NULL) : NULL;
                dump_image(lab, im, 1);
                if (im) CGImageRelease(im);
                if (s && k < 2) dump_props(lab, s, k, "p");
            }
            if (s) CFRelease(s);
        }
        CFRelease(dst);
    }
    CFRelease(out);
    CGImageRelease(i1); CGImageRelease(i2);
    CGColorSpaceRelease(rgb);
}

/* ---------- metadata ---------- */
static void meta_tag(const char *label, CGImageMetadataTagRef t)
{
    if (!t) { emit("%s tag=null", label); return; }
    char ns[200] = "-", px[64] = "-", nm[64] = "-", vs[200] = "-";
    CFStringRef x = CGImageMetadataTagCopyNamespace(t);
    if (x) { CFStringGetCString(x, ns, sizeof ns, kCFStringEncodingUTF8); CFRelease(x); }
    x = CGImageMetadataTagCopyPrefix(t);
    if (x) { CFStringGetCString(x, px, sizeof px, kCFStringEncodingUTF8); CFRelease(x); }
    x = CGImageMetadataTagCopyName(t);
    if (x) { CFStringGetCString(x, nm, sizeof nm, kCFStringEncodingUTF8); CFRelease(x); }
    CFTypeRef v = CGImageMetadataTagCopyValue(t);
    fmt_value(v, vs, sizeof vs);
    if (v) CFRelease(v);
    emit("%s ns=%s prefix=%s name=%s type=%d value=%s", label, ns, px, nm,
         (int)CGImageMetadataTagGetType(t), vs);
}

static int cmp_cfstr(const void *a, const void *b)
{
    char sa[200] = "", sb[200] = "";
    CFStringGetCString(*(CFStringRef *)a, sa, sizeof sa, kCFStringEncodingUTF8);
    CFStringGetCString(*(CFStringRef *)b, sb, sizeof sb, kCFStringEncodingUTF8);
    return strcmp(sa, sb);
}

static void meta_enum(const char *label, CGImageMetadataRef md)
{
    if (!md) { emit("%s md=null", label); return; }
    CFMutableArrayRef paths = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CGImageMetadataEnumerateTagsUsingBlock(md, NULL, NULL, ^bool(CFStringRef path, CGImageMetadataTagRef tag) {
        CFStringRef pc = path ? CFStringCreateCopy(NULL, path) : CFSTR("?");
        CFArrayAppendValue(paths, pc);
        return true;
    });
    CFIndex n = CFArrayGetCount(paths);
    CFStringRef *arr = malloc(sizeof(CFStringRef) * (size_t)(n ? n : 1));
    for (CFIndex i = 0; i < n; i++) arr[i] = (CFStringRef)CFArrayGetValueAtIndex(paths, i);
    qsort(arr, (size_t)n, sizeof arr[0], cmp_cfstr);
    emit("%s tags=%ld", label, (long)n);
    for (CFIndex i = 0; i < n; i++) {
        char b[200] = "?";
        CFStringGetCString(arr[i], b, sizeof b, kCFStringEncodingUTF8);
        CGImageMetadataTagRef t = CGImageMetadataCopyTagWithPath(md, NULL, arr[i]);
        char tb[400];
        if (t) {
            char px[64] = "-", nm[64] = "-", vs[200] = "-";
            CFStringRef x = CGImageMetadataTagCopyPrefix(t);
            if (x) { CFStringGetCString(x, px, sizeof px, kCFStringEncodingUTF8); CFRelease(x); }
            x = CGImageMetadataTagCopyName(t);
            if (x) { CFStringGetCString(x, nm, sizeof nm, kCFStringEncodingUTF8); CFRelease(x); }
            CFTypeRef v = CGImageMetadataTagCopyValue(t);
            fmt_value(v, vs, sizeof vs);
            if (v) CFRelease(v);
            snprintf(tb, sizeof tb, "%s:%s type=%d value=%s", px, nm, (int)CGImageMetadataTagGetType(t), vs);
            CFRelease(t);
        } else {
            snprintf(tb, sizeof tb, "missing");
        }
        emit("%s tag %s %s", label, b, tb);
    }
    free(arr);
    CFRelease(paths);
}

static void meta_cases(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    emit("META.md ok=%d", md != NULL);
    if (!md) return;
    CFErrorRef err = NULL;
    bool reg = CGImageMetadataRegisterNamespaceForPrefix(md, kCGImageMetadataNamespaceTIFF, kCGImageMetadataPrefixTIFF, &err);
    emit("META.register ok=%d", reg ? 1 : 0);
    CGImageMetadataTagRef tag = CGImageMetadataTagCreate(kCGImageMetadataNamespaceTIFF, kCGImageMetadataPrefixTIFF,
                                                         CFSTR("Make"), kCGImageMetadataTypeString, CFSTR("Eden"));
    meta_tag("META.mktag", tag);
    bool set = tag ? CGImageMetadataSetTagWithPath(md, NULL, CFSTR("tiff:Make"), tag) : false;
    emit("META.set ok=%d", set ? 1 : 0);
    bool setv = CGImageMetadataSetValueWithPath(md, NULL, CFSTR("tiff:Model"), CFSTR("F165"));
    emit("META.setvalue ok=%d", setv ? 1 : 0);
    bool svm = CGImageMetadataSetValueMatchingImageProperty(md, kCGImagePropertyTIFFDictionary, kCGImagePropertyTIFFSoftware, CFSTR("eden-test"));
    emit("META.setmatch ok=%d", svm ? 1 : 0);
    meta_enum("META.tags", md);
    CFStringRef sv = CGImageMetadataCopyStringValueWithPath(md, NULL, CFSTR("tiff:Make"));
    char svb[128] = "-";
    if (sv) { CFStringGetCString(sv, svb, sizeof svb, kCFStringEncodingUTF8); CFRelease(sv); }
    emit("META.string tiff:Make=%s", svb);
    CFDataRef xmp = CGImageMetadataCreateXMPData(md, NULL);
    emit("META.xmp len=%ld", xmp ? (long)CFDataGetLength(xmp) : -1L);
    if (xmp) {
        emitvar("META.xmp hash=%016llx", fnv(CFDataGetBytePtr(xmp), (size_t)CFDataGetLength(xmp)));
        CGImageMetadataRef rt = CGImageMetadataCreateFromXMPData(xmp);
        meta_enum("META.rt", rt);
        if (rt) CFRelease(rt);
        CFRelease(xmp);
    }
    bool rm = CGImageMetadataRemoveTagWithPath(md, NULL, CFSTR("tiff:Model"));
    emit("META.remove ok=%d", rm ? 1 : 0);
    meta_enum("META.tags2", md);
    if (tag) CFRelease(tag);
    CFRelease(md);
}

/* ---------- destination metadata ---------- */
static CFDictionaryRef meta_props(void)
{
    CFStringRef ek[3] = {kCGImagePropertyExifColorSpace, kCGImagePropertyExifPixelXDimension, kCGImagePropertyExifPixelYDimension};
    int ecs = 1, ex = 8, ey = 6;
    CFNumberRef ncs = CFNumberCreate(NULL, kCFNumberIntType, &ecs);
    CFNumberRef nx = CFNumberCreate(NULL, kCFNumberIntType, &ex);
    CFNumberRef ny = CFNumberCreate(NULL, kCFNumberIntType, &ey);
    CFTypeRef ev[3] = {ncs, nx, ny};
    CFDictionaryRef exif = CFDictionaryCreate(NULL, (const void **)ek, ev, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef tk[2] = {kCGImagePropertyTIFFMake, kCGImagePropertyTIFFModel};
    CFTypeRef tv[2] = {CFSTR("Eden"), CFSTR("F165")};
    CFDictionaryRef tiff = CFDictionaryCreate(NULL, (const void **)tk, tv, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef gk[2] = {kCGImagePropertyGPSLatitudeRef, kCGImagePropertyGPSLatitude};
    CFTypeRef gv[2] = {CFSTR("N"), NULL};
    double lat = 12.5;
    CFNumberRef nl = CFNumberCreate(NULL, kCFNumberDoubleType, &lat);
    gv[1] = nl;
    CFDictionaryRef gps = CFDictionaryCreate(NULL, (const void **)gk, gv, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef mk[3] = {kCGImagePropertyExifDictionary, kCGImagePropertyTIFFDictionary, kCGImagePropertyGPSDictionary};
    CFTypeRef mv[3] = {exif, tiff, gps};
    CFDictionaryRef props = CFDictionaryCreate(NULL, (const void **)mk, mv, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(exif); CFRelease(tiff); CFRelease(gps);
    if (ncs) CFRelease(ncs);
    if (nx) CFRelease(nx);
    if (ny) CFRelease(ny);
    if (nl) CFRelease(nl);
    return props;
}

static void dstmeta_case(const char *label, CGImageRef im, CFStringRef type)
{
    CFDictionaryRef props = meta_props();
    CFDataRef d = enc_data(im, type, props);
    if (props) CFRelease(props);
    emit("%s metaenc=%d", label, d ? 1 : 0);
    if (!d) return;
    CGImageSourceRef s = CGImageSourceCreateWithData(d, NULL);
    dump_type(label, s);
    if (s) {
        dump_props(label, s, 0, "p0");
        CGImageMetadataRef m = CGImageSourceCopyMetadataAtIndex(s, 0, NULL);
        meta_enum(label, m);
        if (m) CFRelease(m);
        CFRelease(s);
    }
    CFRelease(d);
}

/* ---------- destination orientation ---------- */
static void dest_orient(void)
{
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    unsigned char b[8 * 6 * 3];
    for (size_t i = 0; i < sizeof b; i++) b[i] = (unsigned char)(i * 13 + 5);
    CGImageRef im = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    CGImageDestinationRef dst = CGImageDestinationCreateWithData(out, JPGT, 1, NULL);
    if (dst) {
        int o = 6;
        CFNumberRef on = CFNumberCreate(NULL, kCFNumberIntType, &o);
        CFDictionaryRef dopts = sub_props(kCGImageDestinationOrientation, on);
        CGImageDestinationAddImage(dst, im, dopts);
        BOOL ok = CGImageDestinationFinalize(dst);
        emit("ORIENT.enc ok=%d", ok ? 1 : 0);
        if (ok) {
            CGImageSourceRef s = CGImageSourceCreateWithData(out, NULL);
            dump_props("ORIENT", s, 0, "p0");
            CFNumberRef mx = CFNumberCreate(NULL, kCFNumberIntType, &(int){4});
            CFDictionaryRef to = thumb_props(NULL, mx, kCFBooleanTrue);
            CGImageRef th = s ? CGImageSourceCreateThumbnailAtIndex(s, 0, to) : NULL;
            dump_image("ORIENT.thumb", th, 0);
            if (th) CGImageRelease(th);
            if (to) CFRelease(to);
            if (mx) CFRelease(mx);
            if (s) CFRelease(s);
        }
        if (dopts) CFRelease(dopts);
        if (on) CFRelease(on);
        CFRelease(dst);
    }
    CFRelease(out);
    CGImageRelease(im);
    CGColorSpaceRelease(rgb);
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    RUN_CASE("CONST", dump_consts());
    RUN_CASE("DEC1", {
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        unsigned char rb[8 * 6 * 4];
        for (size_t i = 0; i < sizeof rb; i++) rb[i] = (unsigned char)(i * 29 + 7);
        CGImageRef rgba = mkimg(8, 6, 4, rgb, kCGImageAlphaLast, rb);
        dec_case("DEC.rgba.png", rgba, PNGT, 1);
        dec_case("DEC.rgba.jpg", rgba, JPGT, 0);
        dec_case("DEC.rgba.gif", rgba, GIFT, 1);
        dec_case("DEC.rgba.tif", rgba, TIFFT, 1);
        CGImageRelease(rgba);
        CGColorSpaceRelease(rgb);
    });
    RUN_CASE("DEC2", {
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        unsigned char gb[8 * 6];
        for (size_t i = 0; i < sizeof gb; i++) gb[i] = (unsigned char)(i * 17 + 3);
        CGImageRef gray8 = mkimg(8, 6, 1, gray, kCGImageAlphaNone, gb);
        dec_case("DEC.gray.png", gray8, PNGT, 1);
        dec_case("DEC.gray.jpg", gray8, JPGT, 0);
        dec_case("DEC.gray.tif", gray8, TIFFT, 1);
        CGImageRelease(gray8);
        CGColorSpaceRelease(gray);
    });
    RUN_CASE("BMP", {
        unsigned char p24[2 * 8] = {0, 0, 255, 0, 255, 0, 0xAA, 0xBB,
                                   255, 0, 0, 255, 255, 255, 0xCC, 0xDD};
        bmp_case("BMP.24", make_bmp(2, 2, 24, 0, p24, 8));
        unsigned char p32[2 * 2 * 4] = {0, 0, 255, 128, 0, 255, 0, 255, 255, 0, 0, 64, 255, 255, 255, 0};
        bmp_case("BMP.32td", make_bmp(2, 2, 32, 1, p32, 8));
        unsigned char p8[2 * 4] = {1, 2, 3, 4, 250, 249, 248, 247};
        bmp_case("BMP.8", make_bmp(2, 2, 8, 0, p8, 4));
        unsigned char p1[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        bmp_case("BMP.24x1", make_bmp(4, 1, 24, 0, p1, 12));
    });
    RUN_CASE("OPT", opts_cases());
    RUN_CASE("INC", {
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        unsigned char b[8 * 6 * 3];
        for (size_t i = 0; i < sizeof b; i++) b[i] = (unsigned char)(i * 31 + 9);
        CGImageRef im = mkimg(8, 6, 3, rgb, kCGImageAlphaNone, b);
        CFDataRef png = enc_data(im, PNGT, NULL);
        CFDataRef jpg = CFDataCreate(NULL, inc_jpeg, (CFIndex)inc_jpeg_len);
        inc_case("INC.png", png);
        inc_case("INC.jpg", jpg);
        if (png) CFRelease(png);
        if (jpg) CFRelease(jpg);
        CGImageRelease(im);
        CGColorSpaceRelease(rgb);
    });
    RUN_CASE("MULTI", { multi_gif(); multi_tiff(); });
    RUN_CASE("META", meta_cases());
    RUN_CASE("DSTMETA", {
        CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
        unsigned char b[8 * 6 * 4];
        for (size_t i = 0; i < sizeof b; i++) b[i] = (unsigned char)(i * 23 + 1);
        CGImageRef im = mkimg(8, 6, 4, rgb, kCGImageAlphaLast, b);
        dstmeta_case("DSTMETA.png", im, PNGT);
        dstmeta_case("DSTMETA.jpg", im, JPGT);
        dstmeta_case("DSTMETA.tif", im, TIFFT);
        CGImageRelease(im);
        CGColorSpaceRelease(rgb);
    });
    RUN_CASE("ORIENT", dest_orient());
    return 0;
}
