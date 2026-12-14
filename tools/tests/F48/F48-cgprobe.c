/* SPDX-License-Identifier: MPL-2.0 */
/* F48 CoreGraphics offscreen breadth 3 differential probe: F46 groups plus
tagged PDF structure tree and pattern base space. */
/* (F46) CGPDFScanner/OperatorTable/ContentStream differential probe.
   Builds a small PDF, opens it, scans its content streams and prints the
   operator/operand sequence.  Output must match the macOS host line for line. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFNumber.h>
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFString.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFArray.h>
#include <CoreFoundation/CFPropertyList.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

/* SPI getters: host CoreGraphics exports them, the public SDK does not
   declare them.  Signatures are scalar/pointer-free, validated by the host
   output below (a fresh context reports the documented defaults). */
extern CGFloat CGContextGetLineWidth(CGContextRef);
extern CGLineCap CGContextGetLineCap(CGContextRef);
extern CGLineJoin CGContextGetLineJoin(CGContextRef);
extern CGFloat CGContextGetMiterLimit(CGContextRef);
extern CGFloat CGContextGetAlpha(CGContextRef);
extern CGBlendMode CGContextGetBlendMode(CGContextRef);
extern CGFloat CGContextGetFlatness(CGContextRef);
extern bool CGContextGetShouldAntialias(CGContextRef);
extern bool CGContextGetAllowsAntialiasing(CGContextRef);
extern CGColorRenderingIntent CGContextGetRenderingIntent(CGContextRef);
extern CGFloat CGContextGetCharacterSpacing(CGContextRef);
extern CGTextDrawingMode CGContextGetTextDrawingMode(CGContextRef);
extern CGFontRef CGContextGetFont(CGContextRef);
extern CGFloat CGContextGetFontSize(CGContextRef);
extern bool CGContextGetShouldSmoothFonts(CGContextRef);
extern bool CGContextGetAllowsFontSmoothing(CGContextRef);
extern bool CGContextGetShouldSubpixelPositionFonts(CGContextRef);
extern bool CGContextGetAllowsFontSubpixelPositioning(CGContextRef);
extern bool CGContextGetShouldSubpixelQuantizeFonts(CGContextRef);
extern bool CGContextGetAllowsFontSubpixelQuantization(CGContextRef);

static int g_ops = 0;
static int g_stop_after = -1;

static void emit(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static void writePDF(const char *path) {
    const char *c1 = "q\n1 0 0 1 10 20 cm\n/F1 12 Tf\n(Hello) Tj\n";
    const char *c2 = "0.5 0.25 0.1 rg\n100 200 50 25 re\nf\n[/A /B 3] TJ\n<< /K 7 >> BDC\nQ\n";
    char obj[6][1024];
    int n = snprintf(obj[0], sizeof(obj[0]), "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    n = snprintf(obj[1], sizeof(obj[1]), "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    n = snprintf(obj[2], sizeof(obj[2]), "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
        "/Resources << /Font << /F1 5 0 R >> >> /Contents [4 0 R 6 0 R] >>\nendobj\n");
    n = snprintf(obj[3], sizeof(obj[3]), "4 0 obj\n<< /Length %zu >>\nstream\n%sendstream\nendobj\n", strlen(c1), c1);
    n = snprintf(obj[4], sizeof(obj[4]), "5 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");
    n = snprintf(obj[5], sizeof(obj[5]), "6 0 obj\n<< /Length %zu >>\nstream\n%sendstream\nendobj\n", strlen(c2), c2);
    (void)n;

    FILE *f = fopen(path, "wb");
    if (!f) { printf("pdf-open-fail\n"); return; }
    long off[6];
    fputs("%PDF-1.4\n", f);
    for (int i = 0; i < 6; i++) {
        off[i] = ftell(f);
        fputs(obj[i], f);
    }
    long xref = ftell(f);
    fputs("xref\n0 7\n0000000000 65535 f \n", f);
    for (int i = 0; i < 6; i++) fprintf(f, "%010ld 00000 n \n", off[i]);
    fprintf(f, "trailer\n<< /Size 7 /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", xref);
    fclose(f);
}

static const char *typeName(CGPDFObjectType t) {
    switch (t) {
    case kCGPDFObjectTypeBoolean: return "bool";
    case kCGPDFObjectTypeInteger: return "int";
    case kCGPDFObjectTypeReal: return "real";
    case kCGPDFObjectTypeName: return "name";
    case kCGPDFObjectTypeString: return "string";
    case kCGPDFObjectTypeArray: return "array";
    case kCGPDFObjectTypeDictionary: return "dict";
    case kCGPDFObjectTypeStream: return "stream";
    case kCGPDFObjectTypeNull: return "null";
    default: return "?";
    }
}

static void popAll(CGPDFScannerRef s, const char *op) {
    CGPDFObjectRef o;
    int n = 0;
    printf("op %s pops", op);
    while (CGPDFScannerPopObject(s, &o)) {
        CGPDFObjectType t = CGPDFObjectGetType(o);
        printf(" %s", typeName(t));
        CGPDFReal r;
        CGPDFInteger i;
        const char *name;
        if (CGPDFObjectGetValue(o, kCGPDFObjectTypeReal, &r)) printf("=%.6g", (double)r);
        else if (CGPDFObjectGetValue(o, kCGPDFObjectTypeInteger, &i)) printf("=%ld", (long)i);
        else if (CGPDFObjectGetValue(o, kCGPDFObjectTypeName, &name)) printf("=%s", name);
        n++;
    }
    printf(" count=%d\n", n);
}

static void opGeneric(CGPDFScannerRef s, const char *op) {
    g_ops++;
    if (g_stop_after >= 0 && g_ops >= g_stop_after) {
        printf("op %s stop\n", op);
        CGPDFScannerStop(s);
        return;
    }
    popAll(s, op);
}
#define DECL_CB(name) static void cb_##name(CGPDFScannerRef s, void *info) { (void)info; opGeneric(s, #name); }
DECL_CB(q) DECL_CB(Q) DECL_CB(cm) DECL_CB(Tf) DECL_CB(Tj) DECL_CB(rg) DECL_CB(f)

static void cbTJ(CGPDFScannerRef s, void *info) {
    (void)info;
    g_ops++;
    CGPDFArrayRef a = NULL;
    bool ok = CGPDFScannerPopArray(s, &a);
    printf("op TJ array=%d count=%zu", ok ? 1 : 0, a ? CGPDFArrayGetCount(a) : 0);
    if (a) {
        CGPDFObjectRef o;
        for (size_t i = 0; i < CGPDFArrayGetCount(a); i++) {
            if (!CGPDFArrayGetObject(a, i, &o)) { printf(" bad"); continue; }
            CGPDFObjectType t = CGPDFObjectGetType(o);
            printf(" %s", typeName(t));
            CGPDFInteger n;
            if (CGPDFObjectGetValue(o, kCGPDFObjectTypeInteger, &n)) printf("=%ld", (long)n);
            const char *name;
            if (CGPDFObjectGetValue(o, kCGPDFObjectTypeName, &name)) printf("=%s", name);
        }
    }
    printf("\n");
}

static void cbBDC(CGPDFScannerRef s, void *info) {
    (void)info;
    g_ops++;
    CGPDFDictionaryRef d = NULL;
    bool ok = CGPDFScannerPopDictionary(s, &d);
    printf("op BDC dict=%d count=%zu", ok ? 1 : 0, d ? CGPDFDictionaryGetCount(d) : 0);
    CGPDFInteger k = 0;
    if (d && CGPDFDictionaryGetInteger(d, "K", &k))
        printf(" K=%ld", (long)k);
    printf("\n");
}

static void cbPopChecks(CGPDFScannerRef s, void *info) {
    (void)info;
    g_ops++;
    CGPDFInteger i = -1;
    CGPDFReal r = -1;
    CGPDFStringRef str = NULL;
    CGPDFObjectRef o = NULL;
    CGPDFInteger v = -1;
    bool pi = CGPDFScannerPopInteger(s, &i);
    bool ps = CGPDFScannerPopString(s, &str);
    bool po = CGPDFScannerPopObject(s, &o);
    if (po && o) CGPDFObjectGetValue(o, kCGPDFObjectTypeInteger, &v);
    bool pn = CGPDFScannerPopNumber(s, &r);
    bool pe = CGPDFScannerPopObject(s, &o);
    printf("op re popInteger=%d(%ld) popString=%d popObject=%d(%ld) popNumber=%d(%.6g) popObject2=%d\n",
        pi ? 1 : 0, (long)i, ps ? 1 : 0, po ? 1 : 0, (long)v, pn ? 1 : 0, (double)r, pe ? 1 : 0);
}

static void registerCallbacks(CGPDFOperatorTableRef t) {
    CGPDFOperatorTableSetCallback(t, "q", cb_q);
    CGPDFOperatorTableSetCallback(t, "Q", cb_Q);
    CGPDFOperatorTableSetCallback(t, "cm", cb_cm);
    CGPDFOperatorTableSetCallback(t, "Tf", cb_Tf);
    CGPDFOperatorTableSetCallback(t, "Tj", cb_Tj);
    CGPDFOperatorTableSetCallback(t, "rg", cb_rg);
    CGPDFOperatorTableSetCallback(t, "f", cb_f);
    CGPDFOperatorTableSetCallback(t, "TJ", cbTJ);
    CGPDFOperatorTableSetCallback(t, "BDC", cbBDC);
    CGPDFOperatorTableSetCallback(t, "re", cbPopChecks);
}

static int g_rbLocks, g_rbUnlocks, g_rbReleases;
static char g_rbBuffer[8];

static void renderingBufferSection(void) {
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CFDataAppendBytes(data, (const UInt8 *)"hello", 5);
    CGRenderingBufferProviderRef provider = CGRenderingBufferProviderCreateWithCFData(data);
    printf("rb size=%zu\n", CGRenderingBufferProviderGetSize(provider));
    char *ptr = (char *)CGRenderingBufferLockBytePtr(provider);
    printf("rb lock=%d content=%.5s\n", ptr != NULL ? 1 : 0, ptr ? ptr : "");
    if (ptr) {
        ptr[0] = 'H';
        CGRenderingBufferUnlockBytePtr(provider);
    }
    printf("rb data=%.5s\n", (const char *)CFDataGetBytePtr(data));
    CFRelease(provider);
    CFRelease(data);

    g_rbLocks = g_rbUnlocks = g_rbReleases = 0;
    CGRenderingBufferProviderRef custom = CGRenderingBufferProviderCreate(g_rbBuffer, sizeof(g_rbBuffer),
        ^void *(void *info) { g_rbLocks++; return info; },
        ^void (void *info, void *pointer) { g_rbUnlocks++; },
        ^void (void *info) { g_rbReleases++; });
    void *locked = CGRenderingBufferLockBytePtr(custom);
    printf("rb2 size=%zu lock=%d locks=%d\n", CGRenderingBufferProviderGetSize(custom),
        locked == (void *)g_rbBuffer ? 1 : 0, g_rbLocks);
    CGRenderingBufferUnlockBytePtr(custom);
    printf("rb2 unlocks=%d\n", g_rbUnlocks);
    CGRenderingBufferLockBytePtr(custom);
    CGRenderingBufferUnlockBytePtr(custom);
    printf("rb2 locks2=%d unlocks2=%d\n", g_rbLocks, g_rbUnlocks);
    CFTypeID tid = CGRenderingBufferProviderGetTypeID();
    printf("rb2 typeid-stable=%d nonzero=%d\n", tid == CGRenderingBufferProviderGetTypeID() ? 1 : 0, tid != 0 ? 1 : 0);
    CFRelease(custom);
    printf("rb2 releases=%d\n", g_rbReleases);
}

static void printSpace(const char *tag, CGColorSpaceRef cs) {
    CFStringRef name = cs ? CGColorSpaceGetName(cs) : NULL;
    char buf[128] = "(null)";
    if (name) CFStringGetCString(name, buf, sizeof(buf), kCFStringEncodingUTF8);
    printf("%s name=%s model=%d ncomp=%zu\n", tag, buf,
        cs ? (int)CGColorSpaceGetModel(cs) : -1, cs ? CGColorSpaceGetNumberOfComponents(cs) : (size_t)0);
}

static void colorSpaceSection(void) {
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    printSpace("cs-devrgb", rgb);
    printSpace("cs-srgb", CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    static const unsigned char table[12] = { 255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255 };
    CGColorSpaceRef indexed = CGColorSpaceCreateIndexed(rgb, 3, table);
    printSpace("cs-indexed", indexed);
    printf("cs-indexed count=%zu\n", CGColorSpaceGetColorTableCount(indexed));
    unsigned char out[12];
    memset(out, 0xAA, sizeof(out));
    unsigned char untouched[4] = { 0xAA, 0xAA, 0xAA, 0xAA };
    CGColorSpaceGetColorTable(indexed, out);
    printf("cs-indexed table=");
    for (int i = 0; i < 12; i++) printf("%02x", out[i]);
    printf("\n");
    CGColorSpaceRef base = CGColorSpaceGetBaseColorSpace(indexed);
    printSpace("cs-indexed-base", base);
    printf("cs-indexed-base-same=%d copy=%d\n", base == rgb ? 1 : 0, CGColorSpaceCopyBaseColorSpace(indexed) != NULL);
    printf("cs-devrgb count=%zu base=%d copy=%d\n", CGColorSpaceGetColorTableCount(rgb),
        CGColorSpaceGetBaseColorSpace(rgb) == NULL ? 0 : 1, CGColorSpaceCopyBaseColorSpace(rgb) == NULL ? 0 : 1);
    CGColorSpaceGetColorTable(rgb, untouched);
    printf("cs-devrgb untouched=%02x%02x%02x%02x\n", untouched[0], untouched[1], untouched[2], untouched[3]);
    CGColorSpaceRef pattern = CGColorSpaceCreatePattern(rgb);
    printSpace("cs-pattern", pattern);
    printf("cs-pattern base=%d\n", CGColorSpaceGetBaseColorSpace(pattern) != NULL ? 1 : 0);
}

static const char *spaceNameOrNull(CGColorSpaceRef cs) {
    static char buf[8][128];
    static int i;
    char *b = buf[i++ & 7];
    strcpy(b, "(null)");
    CFStringRef name = cs ? CGColorSpaceGetName(cs) : NULL;
    if (name) CFStringGetCString(name, b, 128, kCFStringEncodingUTF8);
    return b;
}

static void printFlags(const char *tag, CGColorSpaceRef cs) {
    printf("csflags %s ptr=%d name=%s ext=%d supp=%d hdr=%d hlg=%d pq=%d wide=%d itur=%d\n",
        tag, cs ? 1 : 0, spaceNameOrNull(cs),
        cs ? CGColorSpaceUsesExtendedRange(cs) : 0,
        cs ? CGColorSpaceSupportsOutput(cs) : 0,
        cs ? CGColorSpaceIsHDR(cs) : 0,
        cs ? CGColorSpaceIsHLGBased(cs) : 0,
        cs ? CGColorSpaceIsPQBased(cs) : 0,
        cs ? CGColorSpaceIsWideGamutRGB(cs) : 0,
        cs ? CGColorSpaceUsesITUR_2100TF(cs) : 0);
}

static void colorSpaceExtraSection(void) {
    printFlags("srgb", CGColorSpaceCreateWithName(kCGColorSpaceSRGB));
    printFlags("p3", CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3));
    printFlags("p3pq", CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3_PQ));
    printFlags("p3hlg", CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3_HLG));
    printFlags("2020", CGColorSpaceCreateWithName(kCGColorSpaceITUR_2020));
    printFlags("709", CGColorSpaceCreateWithName(kCGColorSpaceITUR_709));
    printFlags("extgray", CGColorSpaceCreateWithName(kCGColorSpaceExtendedGray));
    printFlags("adobe", CGColorSpaceCreateWithName(kCGColorSpaceAdobeRGB1998));
    printFlags("genericxyz", CGColorSpaceCreateWithName(kCGColorSpaceGenericXYZ));

    CGColorSpaceRef devrgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef devgray = CGColorSpaceCreateDeviceGray();
    static const unsigned char table[12] = { 255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255 };
    CGColorSpaceRef indexed = CGColorSpaceCreateIndexed(devrgb, 3, table);
    CGColorSpaceRef pattern = CGColorSpaceCreatePattern(devrgb);
    printf("cssup indexed=%d pattern=%d devrgb=%d gray=%d\n",
        CGColorSpaceSupportsOutput(indexed), CGColorSpaceSupportsOutput(pattern),
        CGColorSpaceSupportsOutput(devrgb), CGColorSpaceSupportsOutput(devgray));

    CGFloat wp[3] = { 0.9505, 1.0, 1.089 }, bp[3] = { 0, 0, 0 }, gamma[3] = { 1.8, 1.8, 1.8 };
    CGFloat range[4] = { 0, 100, -128, 127 };
    printFlags("calgray", CGColorSpaceCreateCalibratedGray(wp, bp, 1.8));
    printFlags("calrgb", CGColorSpaceCreateCalibratedRGB(wp, bp, gamma, NULL));
    printFlags("lab", CGColorSpaceCreateLab(wp, bp, range));

    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
    CGColorSpaceRef p3pq = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3_PQ);
    CGColorSpaceRef gray22 = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
    CGColorSpaceRef extgray = CGColorSpaceCreateWithName(kCGColorSpaceExtendedGray);
    printFlags("srgb.ext", CGColorSpaceCreateExtended(srgb));
    printFlags("srgb.extlin", CGColorSpaceCreateExtendedLinearized(srgb));
    printFlags("srgb.lin", CGColorSpaceCreateLinearized(srgb));
    printFlags("srgb.std", CGColorSpaceCreateCopyWithStandardRange(srgb));
    printFlags("p3.ext", CGColorSpaceCreateExtended(p3));
    printFlags("p3.lin", CGColorSpaceCreateLinearized(p3));
    printFlags("p3pq.ext", CGColorSpaceCreateExtended(p3pq));
    printFlags("p3pq.lin", CGColorSpaceCreateLinearized(p3pq));
    printFlags("p3pq.std", CGColorSpaceCreateCopyWithStandardRange(p3pq));
    printFlags("gray22.ext", CGColorSpaceCreateExtended(gray22));
    printFlags("extgray.std", CGColorSpaceCreateCopyWithStandardRange(extgray));
    printFlags("devrgb.ext", CGColorSpaceCreateExtended(devrgb));
    printFlags("pattern.lin", CGColorSpaceCreateLinearized(pattern));
}

static void printBox(const char *name, CGRect r) {
    printf("%s=%.6g %.6g %.6g %.6g\n", name, r.origin.x, r.origin.y, r.size.width, r.size.height);
}

static int containsBytes(const UInt8 *hay, CFIndex length, const char *needle) {
    size_t m = strlen(needle);
    if (m == 0 || length < (CFIndex)m) return 0;
    for (CFIndex i = 0; i + (CFIndex)m <= length; i++)
        if (memcmp(hay + i, needle, m) == 0) return 1;
    return 0;
}

static char colorCode(unsigned char r, unsigned char g, unsigned char b) {
    if (r == 255 && g == 0 && b == 0) return 'R';
    if (r == 0 && g == 255 && b == 0) return 'G';
    if (r == 0 && g == 0 && b == 255) return 'B';
    if (r == 255 && g == 255 && b == 255) return 'W';
    return '?';
}

static void tiledImageSection(void) {
    unsigned char tilePx[2 * 2 * 4] = {
        255, 0, 0, 255, 0, 255, 0, 255,
        0, 0, 255, 255, 255, 255, 255, 255
    };
    CGContextRef tileCtx = CGBitmapContextCreate(tilePx, 2, 2, 8, 8,
        CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGImageRef tile = CGBitmapContextCreateImage(tileCtx);
    printf("tile-image=%d\n", tile != NULL);
    unsigned char px[6 * 6 * 4];
    memset(px, 0x40, sizeof(px));
    CGContextRef c = CGBitmapContextCreate(px, 6, 6, 8, 6 * 4,
        CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGContextDrawTiledImage(c, CGRectMake(1, 1, 2, 2), tile);
    int counts[5] = { 0, 0, 0, 0, 0 };
    const char *letters = "RGBW?";
    for (int i = 0; i < 6 * 6; i++) {
        char code = colorCode(px[i * 4], px[i * 4 + 1], px[i * 4 + 2]);
        const char *at = strchr(letters, code);
        counts[at ? (int)(at - letters) : 4]++;
    }
    printf("tiled R=%d G=%d B=%d W=%d other=%d\n", counts[0], counts[1], counts[2], counts[3], counts[4]);
    printf("tiled at 0,0=%c 1,1=%c 2,2=%c 3,3=%c 0,1=%c 1,0=%c\n",
        colorCode(px[0], px[1], px[2]), colorCode(px[(1 * 6 + 1) * 4], px[(1 * 6 + 1) * 4 + 1], px[(1 * 6 + 1) * 4 + 2]),
        colorCode(px[(2 * 6 + 2) * 4], px[(2 * 6 + 2) * 4 + 1], px[(2 * 6 + 2) * 4 + 2]),
        colorCode(px[(3 * 6 + 3) * 4], px[(3 * 6 + 3) * 4 + 1], px[(3 * 6 + 3) * 4 + 2]),
        colorCode(px[(0 * 6 + 1) * 4], px[(0 * 6 + 1) * 4 + 1], px[(0 * 6 + 1) * 4 + 2]),
        colorCode(px[(1 * 6 + 0) * 4], px[(1 * 6 + 0) * 4 + 1], px[(1 * 6 + 0) * 4 + 2]));
    CGContextRelease(c);
    CGImageRelease(tile);
    CGContextRelease(tileCtx);
}

static void colorSection(void) {
    CGColorRef srgb = CGColorCreateSRGB(0.1, 0.2, 0.3, 0.4);
    const CGFloat *comp = CGColorGetComponents(srgb);
    printf("color-srgb n=%zu comp=%.6g %.6g %.6g %.6g a=%.6g hr=%.6g\n",
        CGColorGetNumberOfComponents(srgb), comp[0], comp[1], comp[2], comp[3],
        CGColorGetAlpha(srgb), CGColorGetContentHeadroom(srgb));
    printSpace("color-srgb-space", CGColorGetColorSpace(srgb));
    CGColorRef gray = CGColorCreateGenericGrayGamma2_2(0.5, 0.75);
    comp = CGColorGetComponents(gray);
    printf("color-gray22 n=%zu comp=%.6g %.6g hr=%.6g\n", CGColorGetNumberOfComponents(gray),
        comp[0], comp[1], CGColorGetContentHeadroom(gray));
    printSpace("color-gray22-space", CGColorGetColorSpace(gray));
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    printf("color-headroom2=%d headroom0=%d headroom1=%d\n",
        CGColorCreateWithContentHeadroom(2.0, rgb, 1, 0, 0, 1) == NULL ? 1 : 0,
        CGColorCreateWithContentHeadroom(0.0, rgb, 1, 0, 0, 1) != NULL ? 1 : 0,
        CGColorCreateWithContentHeadroom(1.0, rgb, 1, 0, 0, 1) != NULL ? 1 : 0);
}

static void pdfContextSection(void) {
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(data);
    CGRect media = CGRectMake(0, 0, 200, 300);
    CFDataRef mediaData = CFDataCreate(NULL, (const UInt8 *)&media, sizeof(media));
    CFMutableDictionaryRef aux = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(aux, kCGPDFContextTitle, CFSTR("F46 Title"));
    CFDictionarySetValue(aux, kCGPDFContextAuthor, CFSTR("F46 Author"));
    CFDictionarySetValue(aux, kCGPDFContextMediaBox, mediaData);
    CGContextRef ctx = CGPDFContextCreate(consumer, NULL, aux);
    printf("pdfctx=%d\n", ctx != NULL);
    if (ctx) {
        CGRect crop = CGRectMake(10, 10, 150, 250);
        CFDataRef cropData = CFDataCreate(NULL, (const UInt8 *)&crop, sizeof(crop));
        CFMutableDictionaryRef pageInfo = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(pageInfo, kCGPDFContextCropBox, cropData);
        CGPDFContextBeginPage(ctx, pageInfo);
        CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
        CGContextFillRect(ctx, CGRectMake(20, 20, 30, 40));
        CGPDFContextEndPage(ctx);
        const char *xml = "<x:xmpmeta>F46</x:xmpmeta>";
        CFDataRef meta = CFDataCreate(NULL, (const UInt8 *)xml, strlen(xml));
        CGPDFContextAddDocumentMetadata(ctx, meta);
        CGPDFContextClose(ctx);
        CGContextRelease(ctx);
        CFRelease(meta);
        CFRelease(pageInfo);
        CFRelease(cropData);
    }
    CGDataConsumerRelease(consumer);
    CFRelease(aux);
    CFRelease(mediaData);

    CFDataRef pdf = (CFDataRef)data;
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(pdf);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    printf("pdfdoc=%d\n", doc != NULL);
    if (doc) {
        int maj = 0, min = 0;
        CGPDFDocumentGetVersion(doc, &maj, &min);
        printf("pdfver=%d.%d pages=%zu\n", maj, min, CGPDFDocumentGetNumberOfPages(doc));
        printBox("mediabox", CGPDFDocumentGetMediaBox(doc, 1));
        printBox("cropbox", CGPDFDocumentGetCropBox(doc, 1));
        CGPDFDictionaryRef info = CGPDFDocumentGetInfo(doc);
        CGPDFStringRef str = NULL;
        char buf[128] = "?";
        if (info && CGPDFDictionaryGetString(info, "Title", &str)) {
            CFStringRef t = CGPDFStringCopyTextString(str);
            if (t) { CFStringGetCString(t, buf, sizeof(buf), kCFStringEncodingUTF8); CFRelease(t); }
            printf("title=%s\n", buf);
        } else printf("title=missing\n");
        if (info && CGPDFDictionaryGetString(info, "Author", &str)) {
            CFStringRef t = CGPDFStringCopyTextString(str);
            if (t) { CFStringGetCString(t, buf, sizeof(buf), kCFStringEncodingUTF8); CFRelease(t); }
            printf("author=%s\n", buf);
        } else printf("author=missing\n");
        CGPDFDocumentRelease(doc);
    }
    CFDataRef pdfData = (CFDataRef)data;
    const UInt8 *bytes = CFDataGetBytePtr(pdfData);
    CFIndex length = CFDataGetLength(pdfData);
    printf("raw header=%d eof=%d metadata=%d catalog=%d\n",
        containsBytes(bytes, length, "%PDF-"),
        containsBytes(bytes, length, "%%EOF"),
        containsBytes(bytes, length, "/Metadata"),
        containsBytes(bytes, length, "/Type /Catalog") || containsBytes(bytes, length, "/Type/Catalog"));
    CGDataProviderRelease(provider);
    CFRelease(data);
}

static void stateSection(void) {
    unsigned char px[8 * 8 * 4];
    CGContextRef c = CGBitmapContextCreate(px, 8, 8, 8, 8 * 4,
        CGColorSpaceCreateDeviceRGB(), kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    printf("ctx=%d\n", c != NULL ? 1 : 0);
    if (!c) return;
    printf("fresh width=%.6g cap=%d join=%d miter=%.6g alpha=%.6g blend=%d flat=%.6g aa=%d allowsaa=%d iq=%d ri=%d",
        CGContextGetLineWidth(c), (int)CGContextGetLineCap(c), (int)CGContextGetLineJoin(c),
        CGContextGetMiterLimit(c), CGContextGetAlpha(c), (int)CGContextGetBlendMode(c),
        CGContextGetFlatness(c), CGContextGetShouldAntialias(c) ? 1 : 0,
        CGContextGetAllowsAntialiasing(c) ? 1 : 0, (int)CGContextGetInterpolationQuality(c),
        (int)CGContextGetRenderingIntent(c));
    printf(" charsp=%.6g tdm=%d font=%d fs=%.6g smooth=%d\n",
        CGContextGetCharacterSpacing(c), (int)CGContextGetTextDrawingMode(c),
        CGContextGetFont(c) != NULL ? 1 : 0, CGContextGetFontSize(c),
        CGContextGetShouldSmoothFonts(c) ? 1 : 0);

    CGContextSetLineWidth(c, 2.5);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinBevel);
    CGContextSetMiterLimit(c, 3.25);
    CGContextSetAlpha(c, 0.5);
    CGContextSetBlendMode(c, kCGBlendModeMultiply);
    CGContextSetFlatness(c, 0.75);
    CGContextSetShouldAntialias(c, false);
    CGContextSetAllowsAntialiasing(c, false);
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    CGContextSetRenderingIntent(c, kCGRenderingIntentSaturation);
    CGContextSetCharacterSpacing(c, 1.5);
    CGContextSetTextDrawingMode(c, kCGTextStroke);
    CGContextSetFontSize(c, 13.5);
    CGContextSetShouldSmoothFonts(c, false);
    printf("set width=%.6g cap=%d join=%d miter=%.6g alpha=%.6g blend=%d flat=%.6g aa=%d allowsaa=%d iq=%d ri=%d",
        CGContextGetLineWidth(c), (int)CGContextGetLineCap(c), (int)CGContextGetLineJoin(c),
        CGContextGetMiterLimit(c), CGContextGetAlpha(c), (int)CGContextGetBlendMode(c),
        CGContextGetFlatness(c), CGContextGetShouldAntialias(c) ? 1 : 0,
        CGContextGetAllowsAntialiasing(c) ? 1 : 0, (int)CGContextGetInterpolationQuality(c),
        (int)CGContextGetRenderingIntent(c));
    printf(" charsp=%.6g tdm=%d fs=%.6g smooth=%d\n",
        CGContextGetCharacterSpacing(c), (int)CGContextGetTextDrawingMode(c),
        CGContextGetFontSize(c), CGContextGetShouldSmoothFonts(c) ? 1 : 0);

    CGContextSaveGState(c);
    CGContextSetLineWidth(c, 9);
    CGContextSetAlpha(c, 0.25);
    CGContextSetLineCap(c, kCGLineCapSquare);
    CGContextSetAllowsAntialiasing(c, false);
    printf("saved width=%.6g alpha=%.6g cap=%d allowsaa=%d\n", CGContextGetLineWidth(c), CGContextGetAlpha(c), (int)CGContextGetLineCap(c), CGContextGetAllowsAntialiasing(c) ? 1 : 0);
    CGContextRestoreGState(c);
    printf("restored width=%.6g alpha=%.6g cap=%d allowsaa=%d\n", CGContextGetLineWidth(c), CGContextGetAlpha(c), (int)CGContextGetLineCap(c), CGContextGetAllowsAntialiasing(c) ? 1 : 0);

    CGContextSetAlpha(c, 2);
    printf("alpha2=%.6g\n", CGContextGetAlpha(c));
    CGContextSetLineWidth(c, 0);
    printf("width0=%.6g\n", CGContextGetLineWidth(c));
    CGContextSetLineCap(c, (CGLineCap)-1);
    printf("capneg=%d\n", (int)CGContextGetLineCap(c));
    CGContextSetLineJoin(c, (CGLineJoin)-1);
    printf("joinneg=%d\n", (int)CGContextGetLineJoin(c));
    CGContextSetMiterLimit(c, -5);
    printf("miterneg=%.6g\n", CGContextGetMiterLimit(c));
    CGContextSetFlatness(c, 5);
    printf("flat5=%.6g\n", CGContextGetFlatness(c));
    CGContextSetRenderingIntent(c, kCGRenderingIntentDefault);
    printf("ri-default=%d\n", (int)CGContextGetRenderingIntent(c));
    CGContextSetRenderingIntent(c, kCGRenderingIntentPerceptual);
    printf("ri-perceptual=%d\n", (int)CGContextGetRenderingIntent(c));
    CGContextSetRenderingIntent(c, (CGColorRenderingIntent)99);
    printf("ri-invalid=%d\n", (int)CGContextGetRenderingIntent(c));
    CGContextSetLineWidth(c, -5);
    CGContextSetAlpha(c, -1);
    CGContextSetMiterLimit(c, 0);
    CGContextSetLineCap(c, (CGLineCap)5);
    CGContextSetLineJoin(c, (CGLineJoin)9);
    CGContextSetBlendMode(c, (CGBlendMode)99);
    CGContextSetInterpolationQuality(c, (CGInterpolationQuality)9);
    CGContextSetFlatness(c, -1);
    printf("clamp width=%.6g alpha=%.6g miter=%.6g cap=%d join=%d blend=%d iq=%d flat=%.6g\n",
        CGContextGetLineWidth(c), CGContextGetAlpha(c), CGContextGetMiterLimit(c),
        (int)CGContextGetLineCap(c), (int)CGContextGetLineJoin(c), (int)CGContextGetBlendMode(c),
        (int)CGContextGetInterpolationQuality(c), CGContextGetFlatness(c));

    printf("fontflags fresh=%d%d%d%d%d\n", CGContextGetAllowsFontSmoothing(c),
        CGContextGetShouldSubpixelPositionFonts(c), CGContextGetAllowsFontSubpixelPositioning(c),
        CGContextGetShouldSubpixelQuantizeFonts(c), CGContextGetAllowsFontSubpixelQuantization(c));
    CGContextSetAllowsFontSmoothing(c, false);
    CGContextSetShouldSubpixelPositionFonts(c, false);
    CGContextSetAllowsFontSubpixelPositioning(c, false);
    CGContextSetShouldSubpixelQuantizeFonts(c, false);
    CGContextSetAllowsFontSubpixelQuantization(c, false);
    printf("fontflags set=%d%d%d%d%d\n", CGContextGetAllowsFontSmoothing(c),
        CGContextGetShouldSubpixelPositionFonts(c), CGContextGetAllowsFontSubpixelPositioning(c),
        CGContextGetShouldSubpixelQuantizeFonts(c), CGContextGetAllowsFontSubpixelQuantization(c));
    CGContextSaveGState(c);
    CGContextSetAllowsFontSmoothing(c, true);
    CGContextRestoreGState(c);
    printf("fontflags restored=%d\n", CGContextGetAllowsFontSmoothing(c));

    printf("edr default=%.6g", CGContextGetEDRTargetHeadroom(c));
    printf(" set=%.6g", (double)(CGContextSetEDRTargetHeadroom(c, 2.5) ? 1.0 : 0.0));
    printf(" get=%.6g\n", CGContextGetEDRTargetHeadroom(c));
    CGContextSynchronizeAttributes(c);
    CGContextRelease(c);
}

/* ---- F48: tagged PDF structure tree ---- */
static void walkStructElem(CGPDFDictionaryRef d, int depth) {
    if (!d) { printf("%*s(null)\n", depth * 2, ""); return; }
    const char *s = NULL;
    CGPDFDictionaryGetName(d, "S", &s);
    printf("%*sS=%s P=%d Pg=%d", depth * 2, "", s ? s : "-",
        CGPDFDictionaryGetDictionary(d, "P", NULL),
        CGPDFDictionaryGetDictionary(d, "Pg", NULL));
    const char *keys[] = { "Lang", "Alt", "ActualText", "T" };
    for (int i = 0; i < 4; i++) {
        CGPDFStringRef str = NULL;
        if (CGPDFDictionaryGetString(d, keys[i], &str)) {
            CFStringRef t = CGPDFStringCopyTextString(str);
            char buf[64] = "?";
            if (t) { CFStringGetCString(t, buf, sizeof(buf), kCFStringEncodingUTF8); CFRelease(t); }
            printf(" %s=%s", keys[i], buf);
        }
    }
    CGPDFObjectRef k = NULL;
    if (CGPDFDictionaryGetObject(d, "K", &k)) {
        CGPDFObjectType t = CGPDFObjectGetType(k);
        if (t == kCGPDFObjectTypeInteger) {
            CGPDFInteger n = 0;
            CGPDFObjectGetValue(k, t, &n);
            printf(" K=int(%ld)", (long)n);
        } else if (t == kCGPDFObjectTypeArray) {
            CGPDFArrayRef a = NULL;
            CGPDFObjectGetValue(k, t, &a);
            size_t cnt = CGPDFArrayGetCount(a);
            printf(" K=array(%zu)[", cnt);
            for (size_t i = 0; i < cnt; i++) {
                CGPDFObjectRef e = NULL;
                CGPDFArrayGetObject(a, i, &e);
                if (!e) continue;
                CGPDFObjectType et = CGPDFObjectGetType(e);
                if (et == kCGPDFObjectTypeInteger) {
                    CGPDFInteger v = 0;
                    CGPDFObjectGetValue(e, et, &v);
                    printf(" %ld", (long)v);
                } else if (et == kCGPDFObjectTypeDictionary) {
                    CGPDFDictionaryRef ed = NULL;
                    const char *es = NULL;
                    CGPDFObjectGetValue(e, et, &ed);
                    CGPDFDictionaryGetName(ed, "S", &es);
                    printf(" D(%s)", es ? es : "-");
                } else printf(" ?%d", (int)et);
            }
            printf("]");
        } else if (t == kCGPDFObjectTypeDictionary) {
            CGPDFDictionaryRef kd = NULL;
            const char *ks = NULL;
            CGPDFObjectGetValue(k, t, &kd);
            CGPDFDictionaryGetName(kd, "S", &ks);
            printf(" K=dict(%s)", ks ? ks : "-");
        } else printf(" K=type%d", (int)t);
    } else printf(" K=none");
    printf(" n=%zu\n", CGPDFDictionaryGetCount(d));

    CGPDFArrayRef ka = NULL;
    if (CGPDFDictionaryGetArray(d, "K", &ka)) {
        size_t cnt = CGPDFArrayGetCount(ka);
        for (size_t i = 0; i < cnt; i++) {
            CGPDFDictionaryRef child = NULL;
            CGPDFArrayGetDictionary(ka, i, &child);
            if (child) walkStructElem(child, depth + 1);
        }
    } else {
        CGPDFDictionaryRef kd = NULL;
        if (CGPDFDictionaryGetDictionary(d, "K", &kd)) walkStructElem(kd, depth + 1);
    }
}

static void cbF48BDC(CGPDFScannerRef s, void *info) {
    (void)info;
    CGPDFDictionaryRef props = NULL;
    const char *tag = NULL;
    bool pd = CGPDFScannerPopDictionary(s, &props);
    bool pn = CGPDFScannerPopName(s, &tag);
    CGPDFInteger mcid = -1;
    if (props) CGPDFDictionaryGetInteger(props, "MCID", &mcid);
    printf("bdc tag=%s dict=%d mcid=%ld\n", pn ? tag : "?", pd ? 1 : 0, (long)mcid);
}

static void cbF48EMC(CGPDFScannerRef s, void *info) {
    (void)info; (void)s;
    printf("emc\n");
}

static int g_tagOps;
static void cbTagOp(CGPDFScannerRef s, void *info) { (void)s; (void)info; g_tagOps++; }

static void tagSection(void) {
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(data);
    CGContextRef ctx = CGPDFContextCreate(consumer, &(CGRect){{0,0},{200,200}}, NULL);
    printf("tag-ctx=%d\n", ctx != NULL);
    CGPDFContextBeginPage(ctx, NULL);
    CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
    CGContextFillRect(ctx, CGRectMake(10, 10, 20, 20));
    CGPDFContextBeginTag(ctx, CGPDFTagTypeDocument, NULL);
    CGContextFillRect(ctx, CGRectMake(20, 20, 20, 20));
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(props, kCGPDFTagPropertyActualText, CFSTR("AT"));
    CFDictionarySetValue(props, kCGPDFTagPropertyAlternativeText, CFSTR("ALT"));
    CFDictionarySetValue(props, kCGPDFTagPropertyTitleText, CFSTR("TT"));
    CFDictionarySetValue(props, kCGPDFTagPropertyLanguageText, CFSTR("en-US"));
    CGPDFContextBeginTag(ctx, CGPDFTagTypeParagraph, props);
    CGContextFillRect(ctx, CGRectMake(30, 30, 20, 20));
    CGPDFContextBeginTag(ctx, CGPDFTagTypeSpan, NULL);
    CGContextFillRect(ctx, CGRectMake(40, 40, 20, 20));
    CGPDFContextEndTag(ctx);
    CGPDFContextEndTag(ctx);
    CGPDFContextEndTag(ctx);
    CGPDFContextEndTag(ctx);
    CGPDFContextEndPage(ctx);
    CGPDFContextClose(ctx);
    CGContextRelease(ctx);
    CGDataConsumerRelease(consumer);
    CFRelease(props);

    CGDataProviderRef provider = CGDataProviderCreateWithCFData((CFDataRef)data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    printf("tag-doc=%d pages=%zu\n", doc != NULL, doc ? CGPDFDocumentGetNumberOfPages(doc) : 0);
    if (doc) {
        CGPDFDictionaryRef catalog = CGPDFDocumentGetCatalog(doc);
        CGPDFDictionaryRef root = NULL;
        printf("tag-catalog=%d markinfo=%d structroot=%d\n",
            catalog != NULL,
            catalog && CGPDFDictionaryGetDictionary(catalog, "MarkInfo", NULL),
            catalog && CGPDFDictionaryGetDictionary(catalog, "StructTreeRoot", &root));
        printf("tag-root=%d\n", root != NULL ? 1 : 0);
        if (root) walkStructElem(root, 1);

        CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
        printf("tag-page=%d\n", page != NULL);
        if (page == NULL) { CGPDFDocumentRelease(doc); CGDataProviderRelease(provider); return; }
        CGPDFContentStreamRef cs = CGPDFContentStreamCreateWithPage(page);
        CFArrayRef tagStreams = CGPDFContentStreamGetStreams(cs);
        printf("tag-streams=%ld\n", tagStreams ? (long)CFArrayGetCount(tagStreams) : -1L);
        if (tagStreams && CFArrayGetCount(tagStreams) > 0) {
            CGPDFStreamRef st = (CGPDFStreamRef)CFArrayGetValueAtIndex(tagStreams, 0);
            CGPDFDataFormat fmt = CGPDFDataFormatRaw;
            CFDataRef sd = st ? CGPDFStreamCopyData(st, &fmt) : NULL;
            printf("F48-CGPROBE content len=%ld fmt=%d", sd ? (long)CFDataGetLength(sd) : -1L, (int)fmt);
            if (sd) {
                const UInt8 *b = CFDataGetBytePtr(sd);
                long n = (long)CFDataGetLength(sd);
                printf(" text=[");
                for (long i = 0; i < n && i < 100; i++)
                    putchar((b[i] >= 32 && b[i] < 127) ? b[i] : '.');
                printf("]");
                CFRelease(sd);
            }
            printf("\n");
        }
        CGPDFOperatorTableRef table = CGPDFOperatorTableCreate();
        CGPDFOperatorTableSetCallback(table, "BDC", cbF48BDC);
        CGPDFOperatorTableSetCallback(table, "EMC", cbF48EMC);
        /* Count fills only: the host writer spells rects "re f", ours
           "m l l l h f"; f is the common terminator. */
        CGPDFOperatorTableSetCallback(table, "f", cbTagOp);
        CGPDFScannerRef scanner = CGPDFScannerCreate(cs, table, NULL);
        g_tagOps = 0;
        printf("tag-scan=%d ops=%d\n", CGPDFScannerScan(scanner) ? 1 : 0, g_tagOps);
        CGPDFScannerRelease(scanner);
        CGPDFOperatorTableRelease(table);
        CGPDFContentStreamRelease(cs);
        CGPDFDocumentRelease(doc);
    }
    CGDataProviderRelease(provider);
    CFRelease(data);
}

/* ---- F48: pattern base space drawing ---- */
static unsigned char g_px[8 * 8 * 4];
static int g_patternCalls;

static void patternCB(void *info, CGContextRef ctx) {
    (void)info;
    g_patternCalls++;
    CGContextFillRect(ctx, CGRectMake(0, 0, 2, 2));
}

static void patternDigest(const char *tag, CGContextRef ctx) {
    CGContextFlush(ctx);
    printf("pattern %s", tag);
    const int at[3][2] = { {0,0}, {1,1}, {3,3} };
    for (int i = 0; i < 3; i++) {
        const unsigned char *p = &g_px[((7 - at[i][1]) * 8 + at[i][0]) * 4];
        printf(" p%d%d=%02x%02x%02x%02x", at[i][0], at[i][1], p[0], p[1], p[2], p[3]);
    }
    int nonzero = 0;
    for (int i = 0; i < 8 * 8; i++)
        if (g_px[i*4] || g_px[i*4+1] || g_px[i*4+2]) nonzero++;
    printf(" nz=%d calls=%d\n", nonzero, g_patternCalls);
    g_patternCalls = 0;
    memset(g_px, 0, sizeof(g_px));
}

static void patternSection(void) {
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef patternSpace = CGColorSpaceCreatePattern(rgb);
    CGColorSpaceRef patternGray = CGColorSpaceCreatePattern(gray);
    CGColorSpaceRef patternNoBase = CGColorSpaceCreatePattern(NULL);
    CGPatternCallbacks cb = { 0, patternCB, NULL };
    CGPatternRef uncolored = CGPatternCreate(NULL, CGRectMake(0, 0, 2, 2),
        CGAffineTransformIdentity, 2, 2, kCGPatternTilingNoDistortion, false, &cb);
    CGPatternRef colored = CGPatternCreate(NULL, CGRectMake(0, 0, 2, 2),
        CGAffineTransformIdentity, 2, 2, kCGPatternTilingNoDistortion, true, &cb);
    CGContextRef ctx = CGBitmapContextCreate(g_px, 8, 8, 8, 8 * 4, rgb,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    printf("pattern ctx=%d\n", ctx != NULL);
    CGFloat red[4] = { 1, 0, 0, 1 };
    CGFloat green[4] = { 0, 1, 0, 1 };
    CGFloat white[2] = { 1, 1 };

    CGContextSetFillColorSpace(ctx, patternSpace);
    CGContextSetFillPattern(ctx, uncolored, red);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));
    patternDigest("uncolored-rgb-red", ctx);

    CGContextSetFillColorSpace(ctx, patternSpace);
    CGContextSetFillPattern(ctx, uncolored, green);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));
    patternDigest("uncolored-rgb-green", ctx);

    CGContextSetFillColorSpace(ctx, patternSpace);
    CGContextSetFillPattern(ctx, colored, red);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));
    patternDigest("colored-rgb-red", ctx);

    CGContextSetFillColorSpace(ctx, patternNoBase);
    CGContextSetFillPattern(ctx, uncolored, red);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));
    patternDigest("uncolored-nobase-red", ctx);

    CGContextSetFillColorSpace(ctx, patternGray);
    CGContextSetFillPattern(ctx, uncolored, white);
    CGContextFillRect(ctx, CGRectMake(0, 0, 4, 4));
    patternDigest("uncolored-gray-white", ctx);

    CGContextRelease(ctx);
    CGPatternRelease(uncolored);
    CGPatternRelease(colored);
    CGColorSpaceRelease(rgb);
    CGColorSpaceRelease(gray);
    CGColorSpaceRelease(patternSpace);
    CGColorSpaceRelease(patternGray);
    CGColorSpaceRelease(patternNoBase);
}

/* ---- F48: CGPDFScanner residual operator behavior ---- */
static void writeSimplePDF(const char *path, const char *content) {
    char buf[8192];
    int n = 0;
    long off[5];
    static const char *objs[3] = {
        "<< /Type /Catalog /Pages 2 0 R >>",
        "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100] /Contents 4 0 R >>",
    };
    n += snprintf(buf + n, sizeof(buf) - n, "%%PDF-1.4\n");
    for (int i = 0; i < 3; i++) {
        off[i + 1] = n;
        n += snprintf(buf + n, sizeof(buf) - n, "%d 0 obj\n%s\nendobj\n", i + 1, objs[i]);
    }
    off[4] = n;
    n += snprintf(buf + n, sizeof(buf) - n,
        "4 0 obj\n<< /Length %zu >>\nstream\n%sendstream\nendobj\n", strlen(content), content);
    long xref = n;
    n += snprintf(buf + n, sizeof(buf) - n, "xref\n0 5\n0000000000 65535 f \n");
    for (int i = 1; i <= 4; i++)
        n += snprintf(buf + n, sizeof(buf) - n, "%010ld 00000 n \n", off[i]);
    n += snprintf(buf + n, sizeof(buf) - n,
        "trailer\n<< /Size 5 /Root 1 0 R >>\nstartxref\n%ld\n%%%%EOF\n", xref);
    FILE *f = fopen(path, "wb");
    if (!f) { printf("scan-pdf-open-fail\n"); return; }
    fwrite(buf, 1, (size_t)n, f);
    fclose(f);
}

static void printStack(CGPDFScannerRef s) {
    CGPDFObjectRef o;
    int n = 0;
    while (CGPDFScannerPopObject(s, &o)) {
        if (!o) { printf(" null"); n++; continue; }
        CGPDFObjectType t = CGPDFObjectGetType(o);
        printf(" t%d", (int)t);
        CGPDFInteger i;
        CGPDFReal r;
        const char *name;
        if (CGPDFObjectGetValue(o, kCGPDFObjectTypeInteger, &i)) printf("(%ld)", (long)i);
        else if (CGPDFObjectGetValue(o, kCGPDFObjectTypeReal, &r)) printf("(%g)", (double)r);
        else if (CGPDFObjectGetValue(o, kCGPDFObjectTypeName, &name)) printf("(%s)", name);
        n++;
    }
    printf(" count=%d", n);
}

static int g_zzCalls, g_eiCalls, g_biCalls, g_idCalls;
static void cbResZZ(CGPDFScannerRef s, void *info) { (void)s; (void)info; g_zzCalls++; }
static void cbResEI(CGPDFScannerRef s, void *info) { (void)s; (void)info; g_eiCalls++; }
static void cbResBI(CGPDFScannerRef s, void *info) { (void)s; (void)info; g_biCalls++; }
static void cbResID(CGPDFScannerRef s, void *info) { (void)s; (void)info; g_idCalls++; }

static void scanCase(const char *label, const char *content, int mode) {
    char path[128];
    snprintf(path, sizeof(path), "/tmp/f48-res-%s.pdf", label);
    writeSimplePDF(path, content);
    CFStringRef pathString = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    CFURLRef url = pathString ? CFURLCreateWithFileSystemPath(NULL, pathString, kCFURLPOSIXPathStyle, false) : NULL;
    CGPDFDocumentRef doc = url ? CGPDFDocumentCreateWithURL(url) : NULL;
    printf("scan %s doc=%d\n", label, doc != NULL);
    if (!doc) return;
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    if (page == NULL) { printf("scan %s page=0\n", label); CGPDFDocumentRelease(doc); CFRelease(url); CFRelease(pathString); return; }
    CGPDFContentStreamRef cs = CGPDFContentStreamCreateWithPage(page);
    CGPDFOperatorTableRef table = CGPDFOperatorTableCreate();
    if (mode >= 1) {
        CGPDFOperatorTableSetCallback(table, "zz", cbResZZ);
        CGPDFOperatorTableSetCallback(table, "re", cbResZZ);
    }
    if (mode >= 2) {
        CGPDFOperatorTableSetCallback(table, "EI", cbResEI);
        CGPDFOperatorTableSetCallback(table, "BI", cbResBI);
        CGPDFOperatorTableSetCallback(table, "ID", cbResID);
    }
    CGPDFScannerRef sc = CGPDFScannerCreate(cs, table, NULL);
    bool ok = CGPDFScannerScan(sc);
    printf("scan %s ok=%d leftover:", label, ok ? 1 : 0);
    printStack(sc);
    printf(" zz=%d ei=%d bi=%d id=%d\n", g_zzCalls, g_eiCalls, g_biCalls, g_idCalls);
    g_zzCalls = g_eiCalls = g_biCalls = g_idCalls = 0;
    CGPDFScannerRelease(sc);
    CGPDFOperatorTableRelease(table);
    CGPDFContentStreamRelease(cs);
    CGPDFDocumentRelease(doc);
    CFRelease(url);
    CFRelease(pathString);
    remove(path);
}

static void scannerResidualSection(void) {
    scanCase("unreg-known", "1 2 3 d0\n", 0);
    scanCase("unknown-name", "1 2 zz 3 d0\n", 1);
    scanCase("known-nocb", "1 2 q 3 re\n", 1);
    scanCase("inline", "1 BI /W 2 /H 2 /BPC 8 /CS /G ID \x00\x00\x00\x00 EI 2\n", 0);
    scanCase("inline-cb", "1 BI /W 2 /H 2 /BPC 8 /CS /G ID \x00\x00\x00\x00 EI 2\n", 2);
    scanCase("inline-rgb", "BI /W 2 /H 1 /BPC 8 /CS /RGB ID \x00\x00\x00\x00\x00\x00 EI\n", 2);
}

/* ---- F48: PDF encryption keys ---- */
static long rawFind(const unsigned char *h, long n, const char *needle) {
    long m = (long)strlen(needle);
    for (long i = 0; i + m <= n; i++)
        if (memcmp(h + i, needle, m) == 0) return i;
    return -1;
}

/* Parse the Encrypt dict at depth 1 (dict key order is not part of the
   measured values; nested CF dict keys must not leak into Length etc.). */
typedef struct {
    long v, r, length, p, olen, ulen;
    int hasCF, hasAES, stmF, strF, meta;
    char ohex[256];
} EncInfo;

static void encSkipWs(const unsigned char *h, long n, long *at) {
    while (*at < n && (h[*at] == ' ' || h[*at] == '\n' || h[*at] == '\r' || h[*at] == '\t')) (*at)++;
}

static long encParseInt(const unsigned char *h, long n, long at) {
    encSkipWs(h, n, &at);
    long value = 0;
    int neg = 0;
    if (at < n && h[at] == '-') { neg = 1; at++; }
    while (at < n && h[at] >= '0' && h[at] <= '9') { value = value * 10 + (h[at] - '0'); at++; }
    return neg ? -value : value;
}

static void encParse(const unsigned char *h, long n, long at, EncInfo *e) {
    memset(e, 0, sizeof(*e));
    e->v = e->r = e->length = e->p = -999;
    e->olen = e->ulen = -1;
    /* Back up to this object's "obj" header, then scan forward to the
       matching close of the outer dict. */
    for (long i = at - 3; i >= 0; i--) {
        if (memcmp(h + i, "obj", 3) == 0 && i > 0 && h[i - 1] == ' ') { at = i; break; }
    }
    long spanEnd = n;
    int depth = 0;
    for (long i = at; i + 1 < n; i++) {
        if (h[i] == '<' && h[i + 1] == '<') { depth++; i++; }
        else if (h[i] == '>' && h[i + 1] == '>') {
            depth--;
            i++;
            if (depth == 0) { spanEnd = i + 1; break; }
            if (depth < 0) { spanEnd = i + 1; break; }
        } else if (h[i] == '<' && depth >= 1) {
            /* hex string: skip to '>' so its bytes cannot confuse depth */
            i++;
            while (i < n && h[i] != '>') i++;
        }
    }
    e->hasAES = rawFind(h + at, spanEnd - at, "/AESV2") >= 0;
    depth = 0;
    for (long i = at; i + 1 < spanEnd; i++) {
        if (h[i] == '<' && h[i + 1] == '<') { depth++; i++; continue; }
        if (h[i] == '>' && h[i + 1] == '>') { depth--; i++; continue; }
        if (h[i] == '<') { i++; while (i < spanEnd && h[i] != '>') i++; continue; }
        if (h[i] != '/' || depth != 1) continue;
        char name[32];
        long j = 0;
        i++;
        while (i < spanEnd && ((h[i] >= 'A' && h[i] <= 'Z') || (h[i] >= 'a' && h[i] <= 'z') ||
               (h[i] >= '0' && h[i] <= '9')) && j < 31) name[j++] = h[i++];
        name[j] = 0;
        i--;
        long val = i + 1;
        if (!strcmp(name, "V")) e->v = encParseInt(h, spanEnd, val);
        else if (!strcmp(name, "R")) e->r = encParseInt(h, spanEnd, val);
        else if (!strcmp(name, "Length")) e->length = encParseInt(h, spanEnd, val);
        else if (!strcmp(name, "P")) e->p = encParseInt(h, spanEnd, val);
        else if (!strcmp(name, "CF")) e->hasCF = 1;
        else if (!strcmp(name, "StmF") || !strcmp(name, "StrF")) {
            long k = val;
            encSkipWs(h, spanEnd, &k);
            if (k < spanEnd && h[k] == '/' && rawFind(h + k, spanEnd - k, "/StdCF") == 0) {
                if (name[2] == 'm') e->stmF = 1; else e->strF = 1;
            }
        } else if (!strcmp(name, "EncryptMetadata")) {
            long k = val;
            encSkipWs(h, spanEnd, &k);
            if (k + 4 <= spanEnd && memcmp(h + k, "true", 4) == 0) e->meta = 1;
        } else if (!strcmp(name, "O") || !strcmp(name, "U")) {
            long k = val;
            encSkipWs(h, spanEnd, &k);
            long count = -1;
            if (k < spanEnd && h[k] == '<') {
                count = 0;
                k++;
                char *dst = e->ohex;
                while (k < spanEnd && h[k] != '>') {
                    if (name[0] == 'O' && count < 255) dst[count] = h[k];
                    count++;
                    k++;
                }
                if (name[0] == 'O') dst[count < 255 ? count : 255] = 0;
            }
            if (name[0] == 'O') e->olen = count; else e->ulen = count;
        }
    }
}

static CFMutableDictionaryRef encAux(int keyLength, bool print, bool copy, int64_t permissions, bool usePermissions) {
    CFMutableDictionaryRef aux = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(aux, kCGPDFContextOwnerPassword, CFSTR("owner"));
    CFDictionarySetValue(aux, kCGPDFContextUserPassword, CFSTR("user"));
    if (keyLength) {
        CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, &keyLength);
        CFDictionarySetValue(aux, kCGPDFContextEncryptionKeyLength, number);
        CFRelease(number);
    }
    CFDictionarySetValue(aux, kCGPDFContextAllowsPrinting, print ? kCFBooleanTrue : kCFBooleanFalse);
    CFDictionarySetValue(aux, kCGPDFContextAllowsCopying, copy ? kCFBooleanTrue : kCFBooleanFalse);
    if (usePermissions) {
        CFNumberRef number = CFNumberCreate(NULL, kCFNumberSInt64Type, &permissions);
        CFDictionarySetValue(aux, kCGPDFContextAccessPermissions, number);
        CFRelease(number);
    }
    return aux;
}

static void encCase(const char *label, int keyLength, bool print, bool copy, int64_t permissions, bool usePermissions) {
    CFMutableDictionaryRef aux = encAux(keyLength, print, copy, permissions, usePermissions);
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(data);
    CGContextRef ctx = CGPDFContextCreate(consumer, &(CGRect){{0,0},{100,100}}, aux);
    printf("enc %s ctx=%d", label, ctx != NULL);
    if (ctx) {
        CGPDFContextBeginPage(ctx, NULL);
        CGContextSetRGBFillColor(ctx, 1, 0, 0, 1);
        CGContextFillRect(ctx, CGRectMake(10, 10, 20, 20));
        CGPDFContextEndPage(ctx);
        CGPDFContextClose(ctx);
        CGContextRelease(ctx);
    }
    CGDataConsumerRelease(consumer);
    CFRelease(aux);
    if (ctx == NULL) { printf("\n"); CFRelease(data); return; }

    CFDataRef pdf = (CFDataRef)data;
    long n = (long)CFDataGetLength(pdf);
    const unsigned char *h = CFDataGetBytePtr(pdf);
    long at = rawFind(h, n, "/Filter /Standard");
    printf(" Filter=%d", at >= 0);
    if (at >= 0) {
        EncInfo e;
        encParse(h, n, at, &e);
        printf(" V=%ld R=%ld Length=%ld P=%ld", e.v, e.r, e.length, e.p);
        printf(" CF=%d AES=%d StmF=%d StrF=%d Meta=%d", e.hasCF, e.hasAES, e.stmF, e.strF, e.meta);
        printf(" Olen=%ld Ulen=%ld", e.olen, e.ulen);
        if (e.olen > 0) printf(" O=%s", e.ohex);
    }
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(pdf);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    printf(" doc=%d", doc != NULL);
    if (doc) {
        printf(" enc=%d", CGPDFDocumentIsEncrypted(doc));
        CGPDFDocumentRelease(doc);
    }
    printf("\n");
    CGDataProviderRelease(provider);
    CFRelease(data);
}

static void encryptionSection(void) {
    encCase("default", 0, true, true, 0, false);
    encCase("keylen40", 40, true, true, 0, false);
    encCase("keylen56", 56, true, true, 0, false);
    encCase("keylen128", 128, true, true, 0, false);
    encCase("noprint-nocopy", 0, false, false, 0, false);
    encCase("accessperms-hq", 0, true, true, (1 << 1), true);
    encCase("keylen256", 256, true, true, 0, false);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    tagSection();
    patternSection();
    scannerResidualSection();
    encryptionSection();
    renderingBufferSection();
    tiledImageSection();
    colorSection();
    colorSpaceSection();
    colorSpaceExtraSection();
    pdfContextSection();
    stateSection();
    const char *path = "/tmp/f46-scan.pdf";
    writePDF(path);

    CFURLRef url = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/f46-scan.pdf"),
        kCFURLPOSIXPathStyle, false);
    printf("url=%d\n", url != NULL ? 1 : 0);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithURL(url);
    CFRelease(url);
    printf("doc=%d\n", doc != NULL ? 1 : 0);
    if (!doc) return 1;
    printf("pages=%zu\n", CGPDFDocumentGetNumberOfPages(doc));
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    printf("page=%d\n", page != NULL ? 1 : 0);

    CGPDFContentStreamRef cs = CGPDFContentStreamCreateWithPage(page);
    CFArrayRef streams = CGPDFContentStreamGetStreams(cs);
    printf("streams=%ld\n", streams ? (long)CFArrayGetCount(streams) : -1);

    CGPDFDictionaryRef pageRes = NULL, fontDict = NULL, fontEnt = NULL;
    CGPDFDictionaryGetDictionary(CGPDFPageGetDictionary(page), "Resources", &pageRes);
    if (pageRes) CGPDFDictionaryGetDictionary(pageRes, "Font", &fontDict);
    if (fontDict) CGPDFDictionaryGetDictionary(fontDict, "F1", &fontEnt);
    printf("page-font-entry=%d\n", fontEnt ? (int)CGPDFDictionaryGetCount(fontEnt) : -1);

    /* The host returns an object proxy: resolve it with CGPDFObjectGetValue,
       never by casting (measured on the host). */
    CGPDFObjectRef resObj = CGPDFContentStreamGetResource(cs, "Font", "F1");
    CGPDFDictionaryRef res = NULL;
    bool gotRes = resObj ? CGPDFObjectGetValue(resObj, kCGPDFObjectTypeDictionary, &res) : false;
    printf("resource F1 type=%s got=%d count=%ld", resObj ? typeName(CGPDFObjectGetType(resObj)) : "null",
        gotRes ? 1 : 0, res ? (long)CGPDFDictionaryGetCount(res) : -1L);
    const char *subtype = NULL;
    bool gotSub = res && CGPDFDictionaryGetName(res, "Subtype", &subtype);
    printf(" gotSubtype=%d", gotSub ? 1 : 0);
    if (gotSub) printf(" subtype=%s", subtype);
    printf("\n");
    printf("resource missing=%d\n", CGPDFContentStreamGetResource(cs, "Font", "Nope") == NULL ? 1 : 0);

    CGPDFOperatorTableRef table = CGPDFOperatorTableCreate();
    registerCallbacks(table);
    CGPDFScannerRef scanner = CGPDFScannerCreate(cs, table, NULL);
    g_ops = 0;
    bool ok = CGPDFScannerScan(scanner);
    printf("scan=%d ops=%d\n", ok ? 1 : 0, g_ops);
    CGPDFObjectRef leftover = NULL;
    printf("leftover=%d\n", CGPDFScannerPopObject(scanner, &leftover) ? 1 : 0);
    printf("contentstream-same=%d\n", CGPDFScannerGetContentStream(scanner) == cs ? 1 : 0);
    CGPDFScannerRelease(scanner);

    /* stop: the second q ends the scan */
    scanner = CGPDFScannerCreate(cs, table, NULL);
    g_ops = 0; g_stop_after = 1;
    ok = CGPDFScannerScan(scanner);
    printf("stop-scan=%d ops=%d\n", ok ? 1 : 0, g_ops);
    CGPDFScannerRelease(scanner);
    g_stop_after = -1;

    /* sub-stream: first content stream only, resources from the page */
    CGPDFDictionaryRef pageDict = CGPDFPageGetDictionary(page);
    CGPDFDictionaryRef resources = NULL;
    CGPDFDictionaryGetDictionary(pageDict, "Resources", &resources);
    CGPDFStreamRef stream = (CGPDFStreamRef)CFArrayGetValueAtIndex(streams, 0);
    CGPDFContentStreamRef sub = CGPDFContentStreamCreateWithStream(stream, resources, NULL);
    scanner = CGPDFScannerCreate(sub, table, NULL);
    g_ops = 0;
    ok = CGPDFScannerScan(scanner);
    printf("sub-scan=%d ops=%d\n", ok ? 1 : 0, g_ops);
    CGPDFScannerRelease(scanner);
    CGPDFContentStreamRelease(sub);

    CGPDFOperatorTableRelease(table);
    CGPDFContentStreamRelease(cs);
    CGPDFDocumentRelease(doc);
    remove(path);
    return 0;
}
