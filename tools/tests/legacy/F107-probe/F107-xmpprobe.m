/* SPDX-License-Identifier: MPL-2.0 */
/* F107 ImageIO breadth 10: exact CGImageMetadataCreateXMPData bytes and the
   public enum/option constants. Same source runs on the macOS host and in the
   guest; every output line starts with "F107 ". Host-crash shapes run in a
   forked child (RUN_CASE) so they are recorded, never fatal. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/wait.h>

#define RUN_CASE(label, fn) do { \
    emit("F107 MARK %s", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { fn(); fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("F107 CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

static void emit(const char *fmt, ...)
{
    char buf[16384]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s\n", buf); fflush(stdout);
}
static CFStringRef S(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }
static void escbytes(const unsigned char *p, long n, char *out, size_t cap)
{
    size_t o = 0;
    for (long i = 0; i < n && o + 5 < cap; i++) {
        unsigned char c = p[i];
        if (c == '\\') { out[o++] = '\\'; out[o++] = '\\'; }
        else if (c == '\n') { out[o++] = '\\'; out[o++] = 'n'; }
        else if (c == '\t') { out[o++] = '\\'; out[o++] = 't'; }
        else if (c == '\r') { out[o++] = '\\'; out[o++] = 'r'; }
        else if (c < 0x20 || c == 0x7f) o += (size_t)snprintf(out + o, cap - o, "\\x%02x", c);
        else out[o++] = (char)c;
    }
    out[o] = 0;
}
static void dumpXmp(const char *label, CGImageMetadataRef md)
{
    CFDataRef d = CGImageMetadataCreateXMPData(md, NULL);
    if (!d) { emit("F107 %s xmp=NULL", label); return; }
    char e[14000];
    escbytes(CFDataGetBytePtr(d), (long)CFDataGetLength(d), e, sizeof e);
    emit("F107 %s xmp=%s", label, e);
    CFRelease(d);
}
static void setvs(const char *label, CGImageMetadataRef md, const char *path, const char *v)
{
    CFStringRef sv = S(v);
    int ok = (int)CGImageMetadataSetValueWithPath((CGMutableImageMetadataRef)md, NULL, S(path), sv);
    emit("F107 %s setv %s=%d", label, path, ok);
    if (sv) CFRelease(sv);
}
static void setvn(const char *label, CGImageMetadataRef md, const char *path, double v)
{
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
    int ok = (int)CGImageMetadataSetValueWithPath((CGMutableImageMetadataRef)md, NULL, S(path), n);
    emit("F107 %s setv %s=%d", label, path, ok);
    if (n) CFRelease(n);
}
static void setvb(const char *label, CGImageMetadataRef md, const char *path, int v)
{
    int ok = (int)CGImageMetadataSetValueWithPath((CGMutableImageMetadataRef)md, NULL, S(path), v ? kCFBooleanTrue : kCFBooleanFalse);
    emit("F107 %s setv %s=%d", label, path, ok);
}
static void setvm(const char *label, CGImageMetadataRef md, CFStringRef dict, CFStringRef key, const char *v)
{
    CFStringRef sv = S(v);
    int ok = (int)CGImageMetadataSetValueMatchingImageProperty((CGMutableImageMetadataRef)md, dict, key, sv);
    char kb[256] = "";
    if (key) CFStringGetCString(key, kb, sizeof kb, kCFStringEncodingUTF8);
    emit("F107 %s setvm %s=%s rc=%d", label, kb, v, ok);
    if (sv) CFRelease(sv);
}
static const char *cs(CFStringRef s, char *buf, size_t cap)
{
    if (!s) return "NULL";
    if (!CFStringGetCString(s, buf, cap, kCFStringEncodingUTF8)) return "?";
    return buf;
}
static void qstr(const char *label, CGImageMetadataRef md, const char *path)
{
    CFStringRef p = S(path);
    CFStringRef v = p ? CGImageMetadataCopyStringValueWithPath(md, NULL, p) : NULL;
    char b[1024];
    emit("F107 %s qstr %s=%s", label, path, cs(v, b, sizeof b));
    if (v) CFRelease(v);
    if (p) CFRelease(p);
}
static void dumpAltElems(const char *label, CGImageMetadataRef md, const char *path)
{
    CFStringRef p = S(path);
    CGImageMetadataTagRef t = p ? CGImageMetadataCopyTagWithPath(md, NULL, p) : NULL;
    if (!t) { emit("F107 %s elems tag=NULL", label); if (p) CFRelease(p); return; }
    CFTypeRef v = CGImageMetadataTagCopyValue(t);
    if (!v || CFGetTypeID(v) != CFArrayGetTypeID()) {
        emit("F107 %s elems notArray", label);
    } else {
        CFIndex n = CFArrayGetCount((CFArrayRef)v);
        for (CFIndex i = 0; i < n; i++) {
            CGImageMetadataTagRef e = (CGImageMetadataTagRef)CFArrayGetValueAtIndex((CFArrayRef)v, i);
            CFStringRef nm = e ? CGImageMetadataTagCopyName(e) : NULL;
            CFStringRef val = e ? CGImageMetadataTagCopyValue(e) : NULL;
            char nb[256], vb[1024];
            emit("F107 %s elem[%ld] name=%s value=%s", label, (long)i,
                 cs(nm, nb, sizeof nb),
                 (val && CFGetTypeID(val) == CFStringGetTypeID()) ? cs((CFStringRef)val, vb, sizeof vb) : "nonstring");
            if (nm) CFRelease(nm);
            if (val) CFRelease(val);
        }
    }
    if (v) CFRelease(v);
    CFRelease(t);
    if (p) CFRelease(p);
}
static CFComparisonResult lineCmp(const void *a, const void *b, void *ctx)
{
    (void)ctx;
    return CFStringCompare((CFStringRef)a, (CFStringRef)b, 0);
}
static void dumpTopSorted(const char *label, CGImageMetadataRef md)
{
    CFArrayRef tags = CGImageMetadataCopyTags(md);
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFIndex n = tags ? CFArrayGetCount(tags) : 0;
    for (CFIndex i = 0; i < n; i++) {
        CGImageMetadataTagRef t = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(tags, i);
        CFStringRef px = CGImageMetadataTagCopyPrefix(t);
        CFStringRef nm = CGImageMetadataTagCopyName(t);
        CFStringRef val = CGImageMetadataTagCopyValue(t);
        char pb[64], nb[256], vb[512] = "nonstring";
        if (val && CFGetTypeID(val) == CFStringGetTypeID()) cs((CFStringRef)val, vb, sizeof vb);
        char lb[800];
        snprintf(lb, sizeof lb, "%s:%s=%s", px ? cs(px, pb, sizeof pb) : "", nm ? cs(nm, nb, sizeof nb) : "", vb);
        CFStringRef ls = CFStringCreateWithCString(NULL, lb, kCFStringEncodingUTF8);
        if (ls) { CFArrayAppendValue(lines, ls); CFRelease(ls); }
        if (px) CFRelease(px);
        if (nm) CFRelease(nm);
        if (val) CFRelease(val);
    }
    if (tags) CFRelease(tags);
    CFIndex ln = CFArrayGetCount(lines);
    CFArraySortValues(lines, CFRangeMake(0, ln), lineCmp, NULL);
    for (CFIndex i = 0; i < ln; i++) {
        char b[800];
        emit("F107 %s tag %s", label, cs((CFStringRef)CFArrayGetValueAtIndex(lines, i), b, sizeof b));
    }
    CFRelease(lines);
}

/* ---------- exact XMP bytes ---------- */
static void c_one(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("one", md, "tiff:Make", "Apple");
    dumpXmp("one", md);
    CFRelease(md);
}
static void c_order(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("order", md, "tiff:Model", "M2");
    setvs("order", md, "tiff:Make", "A1");
    setvs("order", md, "xmp:CreatorTool", "tool");
    setvs("order", md, "exif:FNumber", "2.8");
    qstr("order", md, "tiff:Model");
    qstr("order", md, "tiff:Make");
    qstr("order", md, "xmp:CreatorTool");
    qstr("order", md, "exif:FNumber");
    CFRelease(md);
}
static void c_scalars(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvn("scalars", md, "xmp:Rating", 5);
    setvn("scalars", md, "exif:ExposureTime", 0.008);
    setvb("scalars", md, "xmp:FlagT", 1);
    setvb("scalars", md, "xmp:FlagF", 0);
    setvs("scalars", md, "xmp:Label", "");
    qstr("scalars", md, "xmp:Rating");
    qstr("scalars", md, "exif:ExposureTime");
    qstr("scalars", md, "xmp:FlagT");
    qstr("scalars", md, "xmp:FlagF");
    qstr("scalars", md, "xmp:Label");
    CFRelease(md);
}
static void c_escape(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("escape", md, "xmp:Label", "a<b>&\"q\"'apos");
    setvs("escape", md, "xmp:City", "line1\nline2\ttab\rcr");
    setvs("escape", md, "xmp:Uni", "caf\xc3\xa9 \xe2\x82\xac");
    dumpXmp("escape", md);
    CFRelease(md);
}
static void c_struct(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("struct", md, "exif:Flash.Fired", "yes");
    setvn("struct", md, "exif:Flash.RedEyeMode", 2);
    setvs("struct", md, "exif:Flash.Mode", "auto");
    dumpXmp("struct", md);
    CFRelease(md);
}
static void c_arrays(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("arr", md, "dc:subject[0]", "alpha");
    setvs("arr", md, "dc:subject[1]", "beta");
    setvs("arr", md, "dc:subject[2]", "gamma");
    dumpXmp("arr", md);
    CFRelease(md);
}
static void c_alt(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("alt", md, "dc:description[x-default]", "english");
    setvs("alt", md, "dc:description[en]", "hello en");
    setvs("alt", md, "dc:description[de]", "hallo");
    dumpXmp("alt", md);
    CFRelease(md);
}
static void c_qual(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/foo/"), S("foo"), NULL);
    CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/bar/"), S("bar"), NULL);
    setvs("qual", md, "foo:product", "widget");
    setvs("qual", md, "foo:product?bar:manufacturer", "ACME");
    dumpXmp("qual", md);
    CFRelease(md);
}
static void c_register(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/foo/"), S("foo"), NULL);
    setvs("reg", md, "foo:bar", "baz");
    CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/other/"), S("foo"), NULL);
    setvs("reg", md, "foo:Bar", "case2");
    setvs("reg", md, "unreg:thing", "x");
    dumpXmp("reg", md);
    CFRelease(md);
}
static void c_props(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvm("props", md, kCGImagePropertyExifDictionary, kCGImagePropertyExifDateTimeOriginal, "2031:02:03 04:05:06");
    setvm("props", md, kCGImagePropertyExifDictionary, kCGImagePropertyExifFNumber, "2.8");
    setvm("props", md, kCGImagePropertyTIFFDictionary, kCGImagePropertyTIFFOrientation, "6");
    const CFStringRef gpsKeys[] = {
        kCGImagePropertyGPSLatitude, kCGImagePropertyGPSLatitudeRef,
        kCGImagePropertyGPSLongitude, kCGImagePropertyGPSLongitudeRef,
        kCGImagePropertyGPSAltitude, kCGImagePropertyGPSAltitudeRef,
        kCGImagePropertyGPSTimeStamp, kCGImagePropertyGPSDateStamp,
        kCGImagePropertyGPSSpeed, kCGImagePropertyGPSSpeedRef,
        kCGImagePropertyGPSImgDirection, kCGImagePropertyGPSImgDirectionRef,
        kCGImagePropertyGPSDestBearing, kCGImagePropertyGPSDestBearingRef,
        kCGImagePropertyGPSDestDistance, kCGImagePropertyGPSDestDistanceRef,
        kCGImagePropertyGPSDestLatitude, kCGImagePropertyGPSDestLatitudeRef,
        kCGImagePropertyGPSDestLongitude, kCGImagePropertyGPSDestLongitudeRef,
        kCGImagePropertyGPSProcessingMethod, kCGImagePropertyGPSAreaInformation,
        kCGImagePropertyGPSMapDatum, kCGImagePropertyGPSMeasureMode,
        kCGImagePropertyGPSSatellites, kCGImagePropertyGPSStatus,
        kCGImagePropertyGPSTrack, kCGImagePropertyGPSTrackRef,
        kCGImagePropertyGPSDOP, kCGImagePropertyGPSDifferental,
        kCGImagePropertyGPSHPositioningError, kCGImagePropertyGPSVersion,
    };
    for (size_t i = 0; i < sizeof gpsKeys / sizeof gpsKeys[0]; i++)
        setvm("props", md, kCGImagePropertyGPSDictionary, gpsKeys[i], "v1");
    qstr("props", md, "exif:FNumber");
    qstr("props", md, "photoshop:DateCreated");
    qstr("props", md, "tiff:Orientation");
    dumpTopSorted("props", md);
    CFRelease(md);
}
static void c_empty(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    dumpXmp("empty", md);
    CFRelease(md);
}
static void c_tagcreate(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CFStringRef ns = S("http://ns.adobe.com/xap/1.0/");
    CFStringRef px = S("xmp");
    CFStringRef nm = S("BagTag");
    CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFArrayAppendValue(arr, S("one"));
    CFArrayAppendValue(arr, S("two"));
    CGImageMetadataTagRef t = CGImageMetadataTagCreate(ns, px, nm, kCGImageMetadataTypeArrayUnordered, arr);
    if (t) {
        int ok = (int)CGImageMetadataSetTagWithPath(md, NULL, S("xmp:BagTag"), t);
        emit("F107 tagcreate set=%d", ok);
        CFRelease(t);
    } else emit("F107 tagcreate NULL");
    CGImageMetadataTagRef s = CGImageMetadataTagCreate(ns, px, S("SeqTag"), kCGImageMetadataTypeArrayOrdered, arr);
    if (s) {
        int ok = (int)CGImageMetadataSetTagWithPath(md, NULL, S("xmp:SeqTag"), s);
        emit("F107 tagcreate seq=%d", ok);
        CFRelease(s);
    }
    CFRelease(arr); CFRelease(nm); CFRelease(px); CFRelease(ns);
    dumpXmp("tagcreate", md);
    CFRelease(md);
}

/* ---------- XMP -> metadata -> XMP normalization ---------- */
static void fromxmp(const char *label, const char *xmp)
{
    CFDataRef d = CFDataCreate(NULL, (const UInt8 *)xmp, (CFIndex)strlen(xmp));
    CGImageMetadataRef m = d ? CGImageMetadataCreateFromXMPData(d) : NULL;
    emit("F107 %s parse=%d", label, (int)(m != NULL));
    if (m) { dumpXmp(label, m); CFRelease(m); }
    if (d) CFRelease(d);
}
static void c_roundtrip(void)
{
    fromxmp("rt_bag",
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
        "<dc:subject><rdf:Bag><rdf:li>one</rdf:li><rdf:li>two</rdf:li></rdf:Bag></dc:subject>"
        "</rdf:Description></rdf:RDF></x:xmpmeta>");
    {
        const char *x =
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
        "<dc:title><rdf:Alt><rdf:li xml:lang=\"en\">e</rdf:li><rdf:li xml:lang=\"de\">hallo</rdf:li></rdf:Alt></dc:title>"
        "</rdf:Description></rdf:RDF></x:xmpmeta>";
        CFDataRef d = CFDataCreate(NULL, (const UInt8 *)x, (CFIndex)strlen(x));
        CGImageMetadataRef m = d ? CGImageMetadataCreateFromXMPData(d) : NULL;
        emit("F107 rt_alt parse=%d", (int)(m != NULL));
        if (m) {
            dumpXmp("rt_alt", m);
            dumpAltElems("rt_alt", m, "dc:title");
            qstr("rt_alt", m, "dc:title[en]");
            qstr("rt_alt", m, "dc:title[de]");
            CFRelease(m);
        }
        if (d) CFRelease(d);
    }
    fromxmp("rt_struct",
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\">"
        "<exif:Flash rdf:parseType=\"Resource\"><exif:Fired>True</exif:Fired><exif:Mode>2</exif:Mode></exif:Flash>"
        "</rdf:Description></rdf:RDF></x:xmpmeta>");
    fromxmp("rt_esc",
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description rdf:about=\"\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\">"
        "<xmp:Label>a&amp;b&lt;c&gt;d&quot;e</xmp:Label>"
        "</rdf:Description></rdf:RDF></x:xmpmeta>");
    fromxmp("rt_bad", "<x:xmpmeta>not closed");
    fromxmp("rt_notxmp", "hello");
}

/* ---------- constants declared by the public headers ---------- */
static void c_enums(void)
{
    emit("F107 en orient Up=%u UpMirrored=%u Down=%u DownMirrored=%u LeftMirrored=%u Right=%u RightMirrored=%u Left=%u",
         (unsigned)kCGImagePropertyOrientationUp, (unsigned)kCGImagePropertyOrientationUpMirrored,
         (unsigned)kCGImagePropertyOrientationDown, (unsigned)kCGImagePropertyOrientationDownMirrored,
         (unsigned)kCGImagePropertyOrientationLeftMirrored, (unsigned)kCGImagePropertyOrientationRight,
         (unsigned)kCGImagePropertyOrientationRightMirrored, (unsigned)kCGImagePropertyOrientationLeft);
    emit("F107 en tga None=%u RLE=%u", (unsigned)kCGImageTGACompressionNone, (unsigned)kCGImageTGACompressionRLE);
    emit("F107 en mdtype Invalid=%d Default=%d String=%d Unordered=%d Ordered=%d AltArray=%d AltText=%d Struct=%d",
         (int)kCGImageMetadataTypeInvalid, (int)kCGImageMetadataTypeDefault, (int)kCGImageMetadataTypeString,
         (int)kCGImageMetadataTypeArrayUnordered, (int)kCGImageMetadataTypeArrayOrdered,
         (int)kCGImageMetadataTypeAlternateArray, (int)kCGImageMetadataTypeAlternateText, (int)kCGImageMetadataTypeStructure);
    emit("F107 en mderr Unknown=%d UnsupportedFormat=%d BadArgument=%d ConflictingArguments=%d PrefixConflict=%d",
         (int)kCGImageMetadataErrorUnknown, (int)kCGImageMetadataErrorUnsupportedFormat,
         (int)kCGImageMetadataErrorBadArgument, (int)kCGImageMetadataErrorConflictingArguments,
         (int)kCGImageMetadataErrorPrefixConflict);
    emit("F107 en status UnexpectedEOF=%d InvalidData=%d UnknownType=%d ReadingHeader=%d Incomplete=%d Complete=%d",
         (int)kCGImageStatusUnexpectedEOF, (int)kCGImageStatusInvalidData, (int)kCGImageStatusUnknownType,
         (int)kCGImageStatusReadingHeader, (int)kCGImageStatusIncomplete, (int)kCGImageStatusComplete);
    emit("F107 en anim ParameterError=%d CorruptInputImage=%d UnsupportedFormat=%d IncompleteInputImage=%d AllocationFailure=%d",
         (int)kCGImageAnimationStatus_ParameterError, (int)kCGImageAnimationStatus_CorruptInputImage,
         (int)kCGImageAnimationStatus_UnsupportedFormat, (int)kCGImageAnimationStatus_IncompleteInputImage,
         (int)kCGImageAnimationStatus_AllocationFailure);
    emit("F107 en pngfilter none=0x%x sub=0x%x up=0x%x avg=0x%x paeth=0x%x all=0x%x no=0x%x",
         IMAGEIO_PNG_FILTER_NONE, IMAGEIO_PNG_FILTER_SUB, IMAGEIO_PNG_FILTER_UP,
         IMAGEIO_PNG_FILTER_AVG, IMAGEIO_PNG_FILTER_PAETH, IMAGEIO_PNG_ALL_FILTERS, IMAGEIO_PNG_NO_FILTERS);
}

int main(void)
{
    c_enums();
    RUN_CASE("one", c_one);
    RUN_CASE("order", c_order);
    RUN_CASE("scalars", c_scalars);
    RUN_CASE("escape", c_escape);
    RUN_CASE("struct", c_struct);
    RUN_CASE("arrays", c_arrays);
    RUN_CASE("alt", c_alt);
    RUN_CASE("qual", c_qual);
    RUN_CASE("register", c_register);
    RUN_CASE("props", c_props);
    RUN_CASE("empty", c_empty);
    RUN_CASE("tagcreate", c_tagcreate);
    RUN_CASE("roundtrip", c_roundtrip);
    return 0;
}
