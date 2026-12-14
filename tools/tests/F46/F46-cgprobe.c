/* SPDX-License-Identifier: MPL-2.0 */
/* F46 CGPDFScanner/OperatorTable/ContentStream differential probe.
   Builds a small PDF, opens it, scans its content streams and prints the
   operator/operand sequence.  Output must match the macOS host line for line. */
#include <CoreGraphics/CoreGraphics.h>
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

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    renderingBufferSection();
    tiledImageSection();
    colorSection();
    colorSpaceSection();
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
