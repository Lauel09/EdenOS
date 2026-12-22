/* SPDX-License-Identifier: MPL-2.0 */
/* F105 CoreGraphics/Onyx2D offscreen breadth 7 differential probe: the PDF
   interpreter and writer.  A hand-built two-page document is parsed and
   queried (pages, version, boxes, rotation, dictionaries, ID), its pages are
   drawn with antialiasing off, and a document written by CGPDFContext is
   read back with CGPDFDocument and drawn.  "var " lines are measured but not
   gated; each carries an observed reason. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdarg.h>
#include <math.h>

#define W 48
#define H 32

static uint32_t fnv(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static const char *statsPrefix = "";
static const char *statsReason = "";
static void variantBegin(const char *why) { statsPrefix = "var "; statsReason = why; }
static void variantEnd(void) { statsPrefix = ""; statsReason = ""; }

static void varPrintf(const char *format, ...) {
    va_list args;
    printf("%s", statsPrefix);
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
}

static CGContextRef canvas(size_t w, size_t h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(NULL, w, h, 8, 0, cs,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (c) CGContextClearRect(c, CGRectMake(0, 0, w, h));
    return c;
}

static void stats_rgba(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int nz = 0, op = 0, pa = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    uint32_t asum = 0;
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            uint8_t a = d[y * bpr + x * 4 + 3];
            if (!a) continue;
            nz++;
            asum += a;
            if (a == 255) op++; else pa++;
            if ((int)x < minx) minx = (int)x;
            if ((int)x > maxx) maxx = (int)x;
            if ((int)y < miny) miny = (int)y;
            if ((int)y > maxy) maxy = (int)y;
        }
    if (!nz) { minx = maxx = miny = maxy = -1; }
    printf("%s%s digest=%08x nz=%d opaque=%d partial=%d asum=%u bbox=%d,%d,%d,%d%s%s\n",
           statsPrefix, name, fnv(d, bpr * h), nz, op, pa, asum, minx, miny, maxx, maxy,
           statsReason[0] ? " reason=" : "", statsReason);
}

static long h100(double v) {
    if (isnan(v) || isinf(v)) return 999999;
    long r = lround(v * 100.0);
    return r == 0 ? 0 : r;
}

static void prect(const char *label, CGRect r) {
    if (CGRectIsNull(r)) { printf("%s null\n", label); return; }
    if (CGRectIsInfinite(r)) { printf("%s infinite\n", label); return; }
    printf("%s x=%ld y=%ld w=%ld h=%ld\n", label,
           h100(r.origin.x), h100(r.origin.y), h100(r.size.width), h100(r.size.height));
}

static void pctm(const char *label, CGAffineTransform t) {
    printf("%s a=%ld b=%ld c=%ld d=%ld tx=%ld ty=%ld\n", label,
           h100(t.a), h100(t.b), h100(t.c), h100(t.d), h100(t.tx), h100(t.ty));
}

/* ------------------------------------------------------- hand-built PDF */

static size_t build_pdf(char *buf, size_t cap) {
    size_t len = 0, off[8] = {0};
#define AP(...) len += (size_t)snprintf(buf + len, cap - len, __VA_ARGS__)
    static const char *c1 =
        "1 0 0 rg\n"
        "10 10 50 30 re f\n"
        "0 0 1 RG\n"
        "2 w\n"
        "20 60 m 80 60 l S\n"
        "q\n"
        "0 0 100 50 re W n\n"
        "0 0 0 rg\n"
        "15 15 20 20 re f\n"
        "Q\n";
    static const char *c2 = "0 0 1 rg\n10 10 30 30 re f\n";
    AP("%%PDF-1.4\n");
    off[1] = len; AP("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    off[2] = len; AP("2 0 obj\n<< /Type /Pages /Kids [3 0 R 6 0 R] /Count 2 >>\nendobj\n");
    off[3] = len; AP("3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 100] /CropBox [10 10 190 90] /Resources << >> /Contents 4 0 R >>\nendobj\n");
    off[4] = len; AP("4 0 obj\n<< /Length %zu >>\nstream\n%sendstream\nendobj\n", strlen(c1), c1);
    off[5] = len; AP("5 0 obj\n<< /Title (F105 probe) /Author (eden) /Producer (ravynOS) >>\nendobj\n");
    off[6] = len; AP("6 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 50] /Rotate 90 /Resources << >> /Contents 7 0 R >>\nendobj\n");
    off[7] = len; AP("7 0 obj\n<< /Length %zu >>\nstream\n%sendstream\nendobj\n", strlen(c2), c2);
    size_t xref = len;
    AP("xref\n0 8\n0000000000 65535 f \n");
    for (int i = 1; i <= 7; i++) AP("%010zu 00000 n \n", off[i]);
    AP("trailer\n<< /Size 8 /Root 1 0 R /Info 5 0 R /ID [<0102030405060708090a0b0c0d0e0f10><1112131415161718191a1b1c1d1e1f20>] >>\nstartxref\n%zu\n%%%%EOF\n", xref);
#undef AP
    return len;
}

static void pdf_string(const char *name, CGPDFStringRef s) {
    if (s == NULL) { printf("%s (null)\n", name); return; }
    size_t n = CGPDFStringGetLength(s);
    const unsigned char *b = CGPDFStringGetBytePtr(s);
    printf("%s len=%zu bytes=", name, n);
    for (size_t i = 0; i < n; i++) printf("%02x", b[i]);
    printf("\n");
}

/* -------------------------------------------------------------- drawing */

static void draw_shapes(CGContextRef c, double scale) {
    CGContextSetShouldAntialias(c, false);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(2 * scale, 2 * scale, 12 * scale, 8 * scale));
    CGContextSetRGBFillColor(c, 0, 0.5, 0, 1);
    CGContextFillRect(c, CGRectMake(4 * scale, 18 * scale, 10 * scale, 6 * scale));
}

static void draw_page(const char *name, CGPDFPageRef page, CGRect rect, int rotate, int preserve) {
    CGContextRef c = canvas((size_t)rect.size.width, (size_t)rect.size.height);
    if (c == NULL) { printf("%s no-context\n", name); return; }
    CGAffineTransform t = CGPDFPageGetDrawingTransform(page, kCGPDFMediaBox, rect, rotate, preserve != 0);
    pctm(name, t);
    CGContextConcatCTM(c, t);
    CGContextDrawPDFPage(c, page);
    stats_rgba(name, c);
    CGContextRelease(c);
}

static size_t build_pdf_one(char *buf, size_t cap, const char *content) {
    size_t len = 0, off[6] = {0};
#define AP(...) len += (size_t)snprintf(buf + len, cap - len, __VA_ARGS__)
    AP("%%PDF-1.4\n");
    off[1] = len; AP("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    off[2] = len; AP("2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n");
    off[3] = len; AP("3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 48 32] /Resources << >> /Contents 4 0 R >>\nendobj\n");
    off[4] = len; AP("4 0 obj\n<< /Length %zu >>\nstream\n%sendstream\nendobj\n", strlen(content), content);
    off[5] = len; AP("5 0 obj\n<< /Producer (F105) >>\nendobj\n");
    size_t xref = len;
    AP("xref\n0 6\n0000000000 65535 f \n");
    for (int i = 1; i <= 5; i++) AP("%010zu 00000 n \n", off[i]);
    AP("trailer\n<< /Size 6 /Root 1 0 R /Info 5 0 R >>\nstartxref\n%zu\n%%%%EOF\n", xref);
#undef AP
    return len;
}

static void pdf_diag_case(const char *name, const char *content, const char *why) {
    char pdf[4096];
    size_t n = build_pdf_one(pdf, sizeof pdf, content);
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)pdf, (CFIndex)n);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    CGPDFPageRef page = doc ? CGPDFDocumentGetPage(doc, 1) : NULL;
    if (page == NULL) { printf("%s no-page\n", name); return; }
    CGContextRef c = canvas(48, 32);
    CGContextSetShouldAntialias(c, false);
    CGContextConcatCTM(c, CGPDFPageGetDrawingTransform(page, kCGPDFMediaBox, CGRectMake(0, 0, 48, 32), 0, true));
    CGContextDrawPDFPage(c, page);
    variantBegin(why);
    stats_rgba(name, c);
    variantEnd();
    CGContextRelease(c);
    CGPDFDocumentRelease(doc);
    CGDataProviderRelease(provider);
    CFRelease(data);
}

static void pdf_diag_cases(void) {
    pdf_diag_case("pdf-diag-re-f", "0 0 0 rg\n10 10 30 20 re f\n", "pdf re+f");
    pdf_diag_case("pdf-diag-re-f-nocolor", "10 10 30 20 re f\n", "pdf re+f default color");
    pdf_diag_case("pdf-diag-lines-f", "0 0 0 rg\n10 10 m 40 10 l 40 30 l 10 30 l h f\n", "pdf closed lines+f");
    pdf_diag_case("pdf-diag-openlines-f", "0 0 0 rg\n10 10 m 40 10 l 40 30 l 10 30 l f\n", "pdf open lines+f");
    pdf_diag_case("pdf-diag-clip-fill", "10 10 30 20 re W n\n0 0 0 rg\n0 0 48 32 re f\n", "pdf clip+fill");
    pdf_diag_case("pdf-diag-tri-f", "0 0 0 rg\n10 10 m 40 30 l 10 30 l f\n", "pdf triangle+f");
    pdf_diag_case("pdf-diag-re-f-q", "q\n0 0 0 rg\n10 10 30 20 re f\nQ\n", "pdf q+re+f");
    pdf_diag_case("pdf-diag-re-f-twice", "0 0 0 rg\n10 10 30 20 re f\n5 5 10 10 re f\n", "pdf two fills");
    pdf_diag_case("pdf-diag-re-S", "0 0 0 RG\n10 10 30 20 re S\n", "pdf re+stroke");
}

/* ---------------------------------------------- public scanner callbacks */

static CGContextRef scanCtx;
static char scanSeq[256];

static void seqAdd(char c) {
    size_t n = strlen(scanSeq);
    if (n + 1 < sizeof scanSeq) { scanSeq[n] = c; scanSeq[n + 1] = 0; }
}

static void cb_rg(CGPDFScannerRef s, void *info) {
    CGPDFReal r = 0, g = 0, b = 0;
    if (CGPDFScannerPopNumber(s, &b) && CGPDFScannerPopNumber(s, &g) && CGPDFScannerPopNumber(s, &r))
        CGContextSetRGBFillColor(scanCtx, r, g, b, 1);
    seqAdd('g');
}

static void cb_RG(CGPDFScannerRef s, void *info) {
    CGPDFReal r = 0, g = 0, b = 0;
    if (CGPDFScannerPopNumber(s, &b) && CGPDFScannerPopNumber(s, &g) && CGPDFScannerPopNumber(s, &r))
        CGContextSetRGBStrokeColor(scanCtx, r, g, b, 1);
    seqAdd('G');
}

static void cb_w(CGPDFScannerRef s, void *info) {
    CGPDFReal w = 0;
    if (CGPDFScannerPopNumber(s, &w))
        CGContextSetLineWidth(scanCtx, w);
    seqAdd('w');
}

static void cb_m(CGPDFScannerRef s, void *info) {
    CGPDFReal x = 0, y = 0;
    if (CGPDFScannerPopNumber(s, &y) && CGPDFScannerPopNumber(s, &x))
        CGContextMoveToPoint(scanCtx, x, y);
    seqAdd('m');
}

static void cb_l(CGPDFScannerRef s, void *info) {
    CGPDFReal x = 0, y = 0;
    if (CGPDFScannerPopNumber(s, &y) && CGPDFScannerPopNumber(s, &x))
        CGContextAddLineToPoint(scanCtx, x, y);
    seqAdd('l');
}

static void cb_re(CGPDFScannerRef s, void *info) {
    CGPDFReal x = 0, y = 0, w = 0, h = 0;
    int ok = CGPDFScannerPopNumber(s, &h);
    ok = CGPDFScannerPopNumber(s, &w) && ok;
    ok = CGPDFScannerPopNumber(s, &y) && ok;
    ok = CGPDFScannerPopNumber(s, &x) && ok;
    variantBegin("scanner callback");
    printf("scan-re ok=%d x=%ld y=%ld w=%ld h=%ld\n", ok, h100(x), h100(y), h100(w), h100(h));
    variantEnd();
    if (ok)
        CGContextAddRect(scanCtx, CGRectMake(x, y, w, h));
    seqAdd('r');
}

static void cb_f(CGPDFScannerRef s, void *info) {
    CGContextFillPath(scanCtx);
    seqAdd('f');
}

static void cb_S(CGPDFScannerRef s, void *info) {
    CGContextStrokePath(scanCtx);
    seqAdd('S');
}

static void cb_q(CGPDFScannerRef s, void *info) {
    CGContextSaveGState(scanCtx);
    seqAdd('q');
}

static void cb_Q(CGPDFScannerRef s, void *info) {
    CGContextRestoreGState(scanCtx);
    seqAdd('Q');
}

static void cb_W(CGPDFScannerRef s, void *info) {
    CGContextClip(scanCtx);
    seqAdd('W');
}

static void cb_n(CGPDFScannerRef s, void *info) {
    CGContextBeginPath(scanCtx);
    seqAdd('n');
}

static void scan_case(const char *name, const char *content, int render) {
    char pdf[4096];
    size_t n = build_pdf_one(pdf, sizeof pdf, content);
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)pdf, (CFIndex)n);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    CGPDFPageRef page = doc ? CGPDFDocumentGetPage(doc, 1) : NULL;
    if (page == NULL) { printf("%s no-page\n", name); return; }
    CGPDFContentStreamRef cs = CGPDFContentStreamCreateWithPage(page);
    CGPDFOperatorTableRef table = CGPDFOperatorTableCreate();
    CGPDFOperatorTableSetCallback(table, "rg", cb_rg);
    CGPDFOperatorTableSetCallback(table, "RG", cb_RG);
    CGPDFOperatorTableSetCallback(table, "w", cb_w);
    CGPDFOperatorTableSetCallback(table, "m", cb_m);
    CGPDFOperatorTableSetCallback(table, "l", cb_l);
    CGPDFOperatorTableSetCallback(table, "re", cb_re);
    CGPDFOperatorTableSetCallback(table, "f", cb_f);
    CGPDFOperatorTableSetCallback(table, "S", cb_S);
    CGPDFOperatorTableSetCallback(table, "q", cb_q);
    CGPDFOperatorTableSetCallback(table, "Q", cb_Q);
    CGPDFOperatorTableSetCallback(table, "W", cb_W);
    CGPDFOperatorTableSetCallback(table, "n", cb_n);

    CGContextRef c = canvas(48, 32);
    CGContextSetShouldAntialias(c, false);
    CGContextConcatCTM(c, CGPDFPageGetDrawingTransform(page, kCGPDFMediaBox, CGRectMake(0, 0, 48, 32), 0, true));
    scanCtx = c;
    scanSeq[0] = 0;
    CGPDFScannerRef sc = CGPDFScannerCreate(cs, table, NULL);
    CGPDFScannerScan(sc);
    CGPDFScannerRelease(sc);
    variantBegin("scanner sequence");
    printf("%s seq=%s\n", name, scanSeq);
    variantEnd();
    if (render) {
        variantBegin("scanner-driven render");
        stats_rgba(name, c);
        variantEnd();
    }
    CGContextRelease(c);
    CGPDFOperatorTableRelease(table);
    CGPDFContentStreamRelease(cs);
    CGPDFDocumentRelease(doc);
    CGDataProviderRelease(provider);
    CFRelease(data);
}

static void scan_cases(void) {
    scan_case("scan-re-f", "0 0 0 rg\n10 10 30 20 re f\n", 1);
    scan_case("scan-reals-f", "0 0 0 rg\n10.5 10.5 30.5 20.5 re f\n", 1);
    scan_case("scan-re-lines-f", "0 0 0 rg\n10 10 30 20 re 5 5 m 20 5 l 20 15 l 5 15 l h f\n", 1);
    scan_case("scan-p1-seq", "1 0 0 rg\n10 10 50 30 re f\n0 0 1 RG\n2 w\n20 60 m 80 60 l S\nq\n0 0 100 50 re W n\n0 0 0 rg\n15 15 20 20 re f\nQ\n", 0);
}

static void primitive_cases(void) {
    CGContextRef c;

    c = canvas(48, 32);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextAddRect(c, CGRectMake(4, 4, 20, 10));
    CGContextFillPath(c);
    variantBegin("addrect+fill"); stats_rgba("prim-addrect-fill", c); variantEnd();
    CGContextRelease(c);

    c = canvas(48, 32);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextMoveToPoint(c, 4, 4);
    CGContextAddLineToPoint(c, 24, 4);
    CGContextAddLineToPoint(c, 24, 14);
    CGContextAddLineToPoint(c, 4, 14);
    CGContextClosePath(c);
    CGContextFillPath(c);
    variantBegin("closed lines+fill"); stats_rgba("prim-lines-fill", c); variantEnd();
    CGContextRelease(c);

    c = canvas(48, 32);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextMoveToPoint(c, 4, 4);
    CGContextAddLineToPoint(c, 24, 4);
    CGContextAddLineToPoint(c, 24, 14);
    CGContextAddLineToPoint(c, 4, 14);
    CGContextFillPath(c);
    variantBegin("open lines+fill"); stats_rgba("prim-openlines-fill", c); variantEnd();
    CGContextRelease(c);

    c = canvas(48, 32);
    CGContextSetRGBStrokeColor(c, 1, 0, 0, 1);
    CGContextAddRect(c, CGRectMake(4, 4, 20, 10));
    CGContextStrokePath(c);
    variantBegin("addrect+stroke"); stats_rgba("prim-addrect-stroke", c); variantEnd();
    CGContextRelease(c);
}

static void pdf_parse_cases(void) {
    char pdf[8192];
    size_t n = build_pdf(pdf, sizeof pdf);
    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)pdf, (CFIndex)n);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);

    printf("pdf-bytes len=%zu header=%02x%02x%02x%02x\n", n,
           (unsigned char)pdf[0], (unsigned char)pdf[1], (unsigned char)pdf[2], (unsigned char)pdf[3]);
    if (doc == NULL) { printf("pdf-doc (null)\n"); return; }
    printf("pdf-doc pages=%zu encrypted=%d unlocked=%d\n",
           CGPDFDocumentGetNumberOfPages(doc),
           (int)CGPDFDocumentIsEncrypted(doc), (int)CGPDFDocumentIsUnlocked(doc));
    int major = -1, minor = -1;
    CGPDFDocumentGetVersion(doc, &major, &minor);
    printf("pdf-version %d.%d\n", major, minor);
    printf("pdf-allows printing=%d copying=%d\n",
           (int)CGPDFDocumentAllowsPrinting(doc), (int)CGPDFDocumentAllowsCopying(doc));
    for (int page = 1; page <= 2; page++) {
        char label[64];
        snprintf(label, sizeof label, "pdf-p%d-media", page);
        prect(label, CGPDFDocumentGetMediaBox(doc, page));
        snprintf(label, sizeof label, "pdf-p%d-crop", page);
        prect(label, CGPDFDocumentGetCropBox(doc, page));
        printf("pdf-p%d-rotate=%d\n", page, CGPDFDocumentGetRotationAngle(doc, page));
    }
    printf("pdf-p1-cropbox-query ");
    prect("crop", CGPDFDocumentGetCropBox(doc, 1));
    prect("pdf-p1-bleed", CGPDFDocumentGetBleedBox(doc, 1));
    prect("pdf-p1-trim", CGPDFDocumentGetTrimBox(doc, 1));
    prect("pdf-p1-art", CGPDFDocumentGetArtBox(doc, 1));
    prect("pdf-p2-bleed", CGPDFDocumentGetBleedBox(doc, 2));
    prect("pdf-p2-trim", CGPDFDocumentGetTrimBox(doc, 2));
    prect("pdf-p2-art", CGPDFDocumentGetArtBox(doc, 2));
    printf("pdf-perms=%u\n", (unsigned)CGPDFDocumentGetAccessPermissions(doc));

    CGPDFDictionaryRef catalog = CGPDFDocumentGetCatalog(doc);
    CGPDFDictionaryRef info = CGPDFDocumentGetInfo(doc);
    const char *type = NULL;
    if (catalog != NULL && CGPDFDictionaryGetName(catalog, "Type", &type))
        printf("pdf-catalog type=%s\n", type);
    else
        printf("pdf-catalog type=(null)\n");
    CGPDFStringRef title = NULL, author = NULL;
    if (info != NULL && CGPDFDictionaryGetString(info, "Title", &title)) pdf_string("pdf-info-title", title);
    else printf("pdf-info-title (null)\n");
    if (info != NULL && CGPDFDictionaryGetString(info, "Author", &author)) pdf_string("pdf-info-author", author);
    else printf("pdf-info-author (null)\n");

    CGPDFArrayRef id = CGPDFDocumentGetID(doc);
    if (id == NULL) printf("pdf-id (null)\n");
    else {
        printf("pdf-id count=%zu", CGPDFArrayGetCount(id));
        CGPDFStringRef s0 = NULL;
        if (CGPDFArrayGetString(id, 0, &s0) && s0 != NULL)
            printf(" s0len=%zu", CGPDFStringGetLength(s0));
        printf("\n");
    }

    CGPDFPageRef p1 = CGPDFDocumentGetPage(doc, 1);
    CGPDFPageRef p2 = CGPDFDocumentGetPage(doc, 2);
    printf("pdf-p1 number=%zu rotation=%d\n",
           CGPDFPageGetPageNumber(p1), CGPDFPageGetRotationAngle(p1));
    printf("pdf-p2 number=%zu rotation=%d\n",
           CGPDFPageGetPageNumber(p2), CGPDFPageGetRotationAngle(p2));
    printf("pdf-p1-doc-same=%d\n", CGPDFPageGetDocument(p1) == doc);
    CGPDFPageRef p3 = CGPDFDocumentGetPage(doc, 3);
    printf("pdf-p3 null=%d\n", p3 == NULL);
    prect("pdf-p3-boxrect", CGPDFPageGetBoxRect(p3, kCGPDFMediaBox));
    CGPDFDictionaryRef p1dict = CGPDFPageGetDictionary(p1);
    const char *ptype = NULL;
    if (p1dict != NULL && CGPDFDictionaryGetName(p1dict, "Type", &ptype))
        printf("pdf-p1 type=%s\n", ptype);
    else
        printf("pdf-p1 type=(null)\n");
    prect("pdf-p1-boxrect-media", CGPDFPageGetBoxRect(p1, kCGPDFMediaBox));
    prect("pdf-p1-boxrect-crop", CGPDFPageGetBoxRect(p1, kCGPDFCropBox));

    draw_page("pdf-draw-p1", p1, CGRectMake(0, 0, 200, 200), 0, 1);
    draw_page("pdf-draw-p2-rot90", p2, CGRectMake(0, 0, 200, 200), 0, 1);
    draw_page("pdf-draw-p1-rot180", p1, CGRectMake(0, 0, 200, 200), 180, 1);
    draw_page("pdf-draw-p1-crop-nofit", p1, CGRectMake(0, 0, 200, 200), 0, 0);
    draw_page("pdf-draw-p2-rot90-cw", p2, CGRectMake(0, 0, 200, 200), 90, 1);

    CGPDFDocumentRelease(doc);
    CGDataProviderRelease(provider);
    CFRelease(data);
}

/* ------------------------------------------------------------ round trip */

static void pdf_roundtrip_case(void) {
    CFMutableDataRef data = CFDataCreateMutable(NULL, 0);
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(data);
    CGRect media = CGRectMake(0, 0, 64, 48);
    CGContextRef pdf = CGPDFContextCreate(consumer, &media, NULL);
    if (pdf == NULL) { printf("pdf-rt-create (null)\n"); return; }
    CGPDFContextBeginPage(pdf, NULL);
    draw_shapes(pdf, 1.5);
    CGPDFContextEndPage(pdf);
    CGPDFContextClose(pdf);
    CGContextRelease(pdf);
    CGDataConsumerRelease(consumer);

    variantBegin("writer object layout");
    varPrintf("pdf-rt-data len=%zu head=%02x%02x%02x%02x\n", (size_t)CFDataGetLength(data),
           CFDataGetBytePtr(data)[0], CFDataGetBytePtr(data)[1],
           CFDataGetBytePtr(data)[2], CFDataGetBytePtr(data)[3]);
    variantEnd();

    CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
    CGPDFDocumentRef doc = CGPDFDocumentCreateWithProvider(provider);
    if (doc == NULL) { printf("pdf-rt-doc (null)\n"); return; }
    printf("pdf-rt-doc pages=%zu\n", CGPDFDocumentGetNumberOfPages(doc));
    prect("pdf-rt-media", CGPDFDocumentGetMediaBox(doc, 1));
    CGPDFPageRef page = CGPDFDocumentGetPage(doc, 1);
    draw_page("pdf-rt-draw", page, CGRectMake(0, 0, 64, 48), 0, 1);

    CGContextRef direct = canvas(64, 48);
    draw_shapes(direct, 1.5);
    stats_rgba("pdf-rt-direct", direct);
    CGContextRelease(direct);

    CGPDFDocumentRelease(doc);
    CGDataProviderRelease(provider);
    CFRelease(data);
}

int main(void) {
    printf("F105-CGPROBE v1\n");
    pdf_parse_cases();
    pdf_diag_cases();
    scan_cases();
    primitive_cases();
    pdf_roundtrip_case();
    printf("F105-CGPROBE done\n");
    return 0;
}
