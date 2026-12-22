/* SPDX-License-Identifier: MPL-2.0 */
#include "PrintCore.h"

#include <CoreFoundation/CFRuntime.h>

/* Pure-C CoreGraphics PDF context imports (avoids ObjC-only CG headers) */
typedef void *CGDataConsumerRef;
extern const CFStringRef kCGPDFContextMediaBox;
extern const CFStringRef kCGPDFContextTitle;
extern CGDataConsumerRef CGDataConsumerCreateWithCFData(CFMutableDataRef data);
extern void CGDataConsumerRelease(CGDataConsumerRef consumer);
extern CGContextRef CGPDFContextCreate(CGDataConsumerRef consumer, const CGRect *mediaBox, CFDictionaryRef auxiliaryInfo);
extern CGContextRef CGPDFContextCreateWithURL(CFURLRef url, const CGRect *mediaBox, CFDictionaryRef auxiliaryInfo);
extern void CGPDFContextBeginPage(CGContextRef context, CFDictionaryRef pageInfo);
extern void CGPDFContextEndPage(CGContextRef context);
extern void CGPDFContextClose(CGContextRef context);
extern void CGContextRelease(CGContextRef context);
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ============================================================================
 * Compile-Time ABI Parity Checks against MacOSX.sdk (64-bit arm64 / amd64)
 * ============================================================================ */

_Static_assert(sizeof(PMRect) == 32, "PMRect must be 32 bytes");
_Static_assert(sizeof(PMPaperMargins) == 32, "PMPaperMargins must be 32 bytes");
_Static_assert(sizeof(PMResolution) == 16, "PMResolution must be 16 bytes");
_Static_assert(sizeof(PMOrientation) == 2, "PMOrientation must be 2 bytes");
_Static_assert(sizeof(PMDuplexMode) == 4, "PMDuplexMode must be 4 bytes");
_Static_assert(sizeof(PMDestinationType) == 2, "PMDestinationType must be 2 bytes");
_Static_assert(offsetof(PMRect, top) == 0, "PMRect.top offset must be 0");
_Static_assert(offsetof(PMRect, left) == 8, "PMRect.left offset must be 8");
_Static_assert(offsetof(PMRect, bottom) == 16, "PMRect.bottom offset must be 16");
_Static_assert(offsetof(PMRect, right) == 24, "PMRect.right offset must be 24");

/* ============================================================================
 * Internal CFRuntime Structs
 * ============================================================================ */

struct OpaquePMPaper {
    CFRuntimeBase base;
    CFStringRef id;
    CFStringRef name;
    CFStringRef ppdName;
    double width;
    double height;
    PMPaperMargins margins;
};

struct OpaquePMPageFormat {
    CFRuntimeBase base;
    PMPaper paper;
    PMOrientation orientation;
    PMRect adjustedPageRect;
    PMRect adjustedPaperRect;
};

struct OpaquePMPrintSettings {
    CFRuntimeBase base;
    CFStringRef jobName;
    UInt32 copies;
    Boolean collate;
    PMDuplexMode duplex;
    UInt32 firstPage;
    UInt32 lastPage;
    PMDestinationType destType;
    CFStringRef destFormat;
    CFURLRef destLocation;
    PMResolution outputResolution;
    CFMutableDictionaryRef values;
};

struct OpaquePMPrinter {
    CFRuntimeBase base;
    CFStringRef printerID;
    CFArrayRef paperList;
    PMResolution resolutions[2];
    UInt32 resolutionCount;
};

struct OpaquePMPrintSession {
    CFRuntimeBase base;
    PMPrinter currentPrinter;
    PMPrintSettings activeSettings;
    PMPageFormat activePageFormat;
    CGContextRef pdfContext;
    CFMutableDataRef fallbackPdfData;
    Boolean inDocument;
    Boolean inPage;
};

static CFTypeID g_pm_paper_tid = _kCFRuntimeNotATypeID;
static CFTypeID g_pm_page_format_tid = _kCFRuntimeNotATypeID;
static CFTypeID g_pm_print_settings_tid = _kCFRuntimeNotATypeID;
static CFTypeID g_pm_printer_tid = _kCFRuntimeNotATypeID;
static CFTypeID g_pm_session_tid = _kCFRuntimeNotATypeID;
static pthread_once_t g_pm_types_once = PTHREAD_ONCE_INIT;

static void pm_paper_finalize(CFTypeRef cf) {
    struct OpaquePMPaper *p = (struct OpaquePMPaper *)(uintptr_t)cf;
    if (p->id) {
        CFRelease(p->id);
        p->id = NULL;
    }
    if (p->name) {
        CFRelease(p->name);
        p->name = NULL;
    }
    if (p->ppdName) {
        CFRelease(p->ppdName);
        p->ppdName = NULL;
    }
}

static void pm_page_format_finalize(CFTypeRef cf) {
    struct OpaquePMPageFormat *pf = (struct OpaquePMPageFormat *)(uintptr_t)cf;
    if (pf->paper) {
        CFRelease(pf->paper);
        pf->paper = NULL;
    }
}

static void pm_print_settings_finalize(CFTypeRef cf) {
    struct OpaquePMPrintSettings *ps = (struct OpaquePMPrintSettings *)(uintptr_t)cf;
    if (ps->jobName) {
        CFRelease(ps->jobName);
        ps->jobName = NULL;
    }
    if (ps->destFormat) {
        CFRelease(ps->destFormat);
        ps->destFormat = NULL;
    }
    if (ps->destLocation) {
        CFRelease(ps->destLocation);
        ps->destLocation = NULL;
    }
    if (ps->values) {
        CFRelease(ps->values);
        ps->values = NULL;
    }
}

static void pm_printer_finalize(CFTypeRef cf) {
    struct OpaquePMPrinter *pr = (struct OpaquePMPrinter *)(uintptr_t)cf;
    if (pr->printerID) {
        CFRelease(pr->printerID);
        pr->printerID = NULL;
    }
    if (pr->paperList) {
        CFRelease(pr->paperList);
        pr->paperList = NULL;
    }
}

static void pm_session_finalize(CFTypeRef cf) {
    struct OpaquePMPrintSession *s = (struct OpaquePMPrintSession *)(uintptr_t)cf;
    if (s->pdfContext) {
        if (s->inPage) {
            CGPDFContextEndPage(s->pdfContext);
            s->inPage = false;
        }
        if (s->inDocument) {
            CGPDFContextClose(s->pdfContext);
            s->inDocument = false;
        }
        CGContextRelease(s->pdfContext);
        s->pdfContext = NULL;
    }
    if (s->fallbackPdfData) {
        CFRelease(s->fallbackPdfData);
        s->fallbackPdfData = NULL;
    }
    if (s->activeSettings) {
        CFRelease(s->activeSettings);
        s->activeSettings = NULL;
    }
    if (s->activePageFormat) {
        CFRelease(s->activePageFormat);
        s->activePageFormat = NULL;
    }
    if (s->currentPrinter) {
        CFRelease(s->currentPrinter);
        s->currentPrinter = NULL;
    }
}

static const CFRuntimeClass g_pm_paper_class = {
    .version = 0,
    .className = "PMPaper",
    .finalize = pm_paper_finalize,
};

static const CFRuntimeClass g_pm_page_format_class = {
    .version = 0,
    .className = "PMPageFormat",
    .finalize = pm_page_format_finalize,
};

static const CFRuntimeClass g_pm_print_settings_class = {
    .version = 0,
    .className = "PMPrintSettings",
    .finalize = pm_print_settings_finalize,
};

static const CFRuntimeClass g_pm_printer_class = {
    .version = 0,
    .className = "PMPrinter",
    .finalize = pm_printer_finalize,
};

static const CFRuntimeClass g_pm_session_class = {
    .version = 0,
    .className = "PMPrintSession",
    .finalize = pm_session_finalize,
};

static void pm_register_types_impl(void) {
    g_pm_paper_tid = _CFRuntimeRegisterClass(&g_pm_paper_class);
    g_pm_page_format_tid = _CFRuntimeRegisterClass(&g_pm_page_format_class);
    g_pm_print_settings_tid = _CFRuntimeRegisterClass(&g_pm_print_settings_class);
    g_pm_printer_tid = _CFRuntimeRegisterClass(&g_pm_printer_class);
    g_pm_session_tid = _CFRuntimeRegisterClass(&g_pm_session_class);
}

static void pm_ensure_types(void) {
    pthread_once(&g_pm_types_once, pm_register_types_impl);
}

static Boolean pm_is_paper(PMPaper p) {
    pm_ensure_types();
    return p != NULL && CFGetTypeID(p) == g_pm_paper_tid;
}

static Boolean pm_is_page_format(PMPageFormat pf) {
    pm_ensure_types();
    return pf != NULL && CFGetTypeID(pf) == g_pm_page_format_tid;
}

static Boolean pm_is_print_settings(PMPrintSettings ps) {
    pm_ensure_types();
    return ps != NULL && CFGetTypeID(ps) == g_pm_print_settings_tid;
}

static Boolean pm_is_printer(PMPrinter pr) {
    pm_ensure_types();
    return pr != NULL && CFGetTypeID(pr) == g_pm_printer_tid;
}

static Boolean pm_is_session(PMPrintSession s) {
    pm_ensure_types();
    return s != NULL && CFGetTypeID(s) == g_pm_session_tid;
}

/* ============================================================================
 * Internal Helpers
 * ============================================================================ */

static PMPaper pm_paper_alloc(CFStringRef id,
                              CFStringRef name,
                              CFStringRef ppdName,
                              double width,
                              double height,
                              const PMPaperMargins *margins) {
    pm_ensure_types();
    struct OpaquePMPaper *p = (struct OpaquePMPaper *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, g_pm_paper_tid,
        sizeof(struct OpaquePMPaper) - sizeof(CFRuntimeBase), NULL);
    if (!p) {
        return NULL;
    }
    p->id = id ? CFStringCreateCopy(kCFAllocatorDefault, id) : NULL;
    p->name = name ? CFStringCreateCopy(kCFAllocatorDefault, name) : NULL;
    p->ppdName = ppdName ? CFStringCreateCopy(kCFAllocatorDefault, ppdName) : NULL;
    p->width = width;
    p->height = height;
    if (margins) {
        p->margins = *margins;
    } else {
        p->margins.top = 36.0;
        p->margins.left = 18.0;
        p->margins.bottom = 36.0;
        p->margins.right = 18.0;
    }
    return (PMPaper)p;
}

static PMPaper pm_create_default_letter_paper(void) {
    PMPaperMargins m = { 36.0, 18.0, 36.0, 18.0 };
    return pm_paper_alloc(CFSTR("na-letter"), CFSTR("US Letter"), CFSTR("Letter"),
                          612.0, 792.0, &m);
}

static void pm_recompute_rects(struct OpaquePMPageFormat *pf) {
    if (!pf || !pf->paper) {
        return;
    }
    double pw = pf->paper->width;
    double ph = pf->paper->height;
    double mt = pf->paper->margins.top;
    double ml = pf->paper->margins.left;
    double mb = pf->paper->margins.bottom;
    double mr = pf->paper->margins.right;

    if (pf->orientation == kPMLandscape || pf->orientation == kPMReverseLandscape) {
        double tmp = pw;
        pw = ph;
        ph = tmp;
        double n_mt = ml;
        double n_ml = mt;
        double n_mb = mr;
        double n_mr = mb;
        mt = n_mt;
        ml = n_ml;
        mb = n_mb;
        mr = n_mr;
    }

    double page_w = pw - ml - mr;
    double page_h = ph - mt - mb;
    if (page_w < 0.0) {
        page_w = 0.0;
    }
    if (page_h < 0.0) {
        page_h = 0.0;
    }

    pf->adjustedPageRect.top = 0.0;
    pf->adjustedPageRect.left = 0.0;
    pf->adjustedPageRect.bottom = page_h;
    pf->adjustedPageRect.right = page_w;

    pf->adjustedPaperRect.top = -mt;
    pf->adjustedPaperRect.left = -ml;
    pf->adjustedPaperRect.bottom = ph - mt;
    pf->adjustedPaperRect.right = pw - ml;
}

static void pm_dict_set_double(CFMutableDictionaryRef d, CFStringRef key, double val) {
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &val);
    if (num) {
        CFDictionarySetValue(d, key, num);
        CFRelease(num);
    }
}

static void pm_dict_set_u32(CFMutableDictionaryRef d, CFStringRef key, UInt32 val) {
    int64_t v = (int64_t)val;
    CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v);
    if (num) {
        CFDictionarySetValue(d, key, num);
        CFRelease(num);
    }
}

static Boolean pm_dict_get_double(CFDictionaryRef d, CFStringRef key, double *out) {
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) {
        return false;
    }
    return CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, out);
}

static Boolean pm_dict_get_u32(CFDictionaryRef d, CFStringRef key, UInt32 *out) {
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) {
        return false;
    }
    int64_t tmp = 0;
    if (!CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &tmp)) {
        return false;
    }
    *out = (UInt32)tmp;
    return true;
}

static void pm_settings_reset_defaults(struct OpaquePMPrintSettings *ps) {
    if (ps->jobName) {
        CFRelease(ps->jobName);
        ps->jobName = NULL;
    }
    if (ps->destFormat) {
        CFRelease(ps->destFormat);
        ps->destFormat = NULL;
    }
    if (ps->destLocation) {
        CFRelease(ps->destLocation);
        ps->destLocation = NULL;
    }
    if (ps->values) {
        CFDictionaryRemoveAllValues(ps->values);
    }
    ps->copies = 1;
    ps->collate = false;
    ps->duplex = kPMDuplexNone;
    ps->firstPage = 1;
    ps->lastPage = kPMAllPages;
    ps->destType = kPMDestinationPrinter;
    ps->destFormat = CFStringCreateCopy(kCFAllocatorDefault, kPMDocumentFormatPDF);
    ps->outputResolution.hRes = 300.0;
    ps->outputResolution.vRes = 300.0;
}

static int pm_copy_file(const char *src_path, const char *dst_path) {
    int in_fd = open(src_path, O_RDONLY);
    if (in_fd < 0) {
        return -1;
    }
    int out_fd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) {
        close(in_fd);
        return -1;
    }
    unsigned char buf[8192];
    ssize_t n = 0;
    int err = 0;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w <= 0) {
                err = -1;
                break;
            }
            off += w;
        }
        if (err != 0) {
            break;
        }
    }
    if (n < 0) {
        err = -1;
    }
    close(in_fd);
    if (close(out_fd) != 0) {
        err = -1;
    }
    return err;
}

/* ============================================================================
 * Lifecycle: PMRetain / PMRelease
 * ============================================================================ */

OSStatus PMRetain(PMObject object) {
    if (!object) {
        return kPMNoError;
    }
    CFRetain(object);
    return kPMNoError;
}

OSStatus PMRelease(PMObject object) {
    if (!object) {
        return kPMNoError;
    }
    CFRelease(object);
    return kPMNoError;
}

/* ============================================================================
 * PMPaper APIs
 * ============================================================================ */

OSStatus PMPaperCreateCustom(PMPrinter printer,
                             CFStringRef id,
                             CFStringRef name,
                             double width,
                             double height,
                             const PMPaperMargins *margins,
                             PMPaper *paperP) {
    (void)printer;
    if (!paperP || !margins || width <= 0.0 || height <= 0.0) {
        return kPMInvalidParameter;
    }
    *paperP = NULL;
    PMPaper p = pm_paper_alloc(id, name, NULL, width, height, margins);
    if (!p) {
        return kPMAllocationFailure;
    }
    *paperP = p;
    return kPMNoError;
}

OSStatus PMPaperGetWidth(PMPaper paper, double *paperWidth) {
    if (!pm_is_paper(paper)) {
        return kPMInvalidPaper;
    }
    if (!paperWidth) {
        return kPMInvalidParameter;
    }
    *paperWidth = paper->width;
    return kPMNoError;
}

OSStatus PMPaperGetHeight(PMPaper paper, double *paperHeight) {
    if (!pm_is_paper(paper)) {
        return kPMInvalidPaper;
    }
    if (!paperHeight) {
        return kPMInvalidParameter;
    }
    *paperHeight = paper->height;
    return kPMNoError;
}

OSStatus PMPaperGetMargins(PMPaper paper, PMPaperMargins *paperMargins) {
    if (!pm_is_paper(paper)) {
        return kPMInvalidPaper;
    }
    if (!paperMargins) {
        return kPMInvalidParameter;
    }
    *paperMargins = paper->margins;
    return kPMNoError;
}

OSStatus PMPaperGetPPDPaperName(PMPaper paper, CFStringRef *paperName) {
    if (!pm_is_paper(paper)) {
        return kPMInvalidPaper;
    }
    if (!paperName) {
        return kPMInvalidParameter;
    }
    if (!paper->ppdName) {
        *paperName = NULL;
        return kPMNoSuchEntry;
    }
    *paperName = paper->ppdName;
    return kPMNoError;
}

/* ============================================================================
 * PMPageFormat APIs
 * ============================================================================ */

OSStatus PMCreatePageFormatWithPMPaper(PMPageFormat *pageFormat, PMPaper paper) {
    if (!pageFormat) {
        return kPMInvalidParameter;
    }
    *pageFormat = NULL;
    if (!pm_is_paper(paper)) {
        return kPMInvalidPaper;
    }
    pm_ensure_types();
    struct OpaquePMPageFormat *pf = (struct OpaquePMPageFormat *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, g_pm_page_format_tid,
        sizeof(struct OpaquePMPageFormat) - sizeof(CFRuntimeBase), NULL);
    if (!pf) {
        return kPMAllocationFailure;
    }
    pf->paper = (PMPaper)(uintptr_t)CFRetain(paper);
    pf->orientation = kPMPortrait;
    pm_recompute_rects(pf);
    *pageFormat = (PMPageFormat)pf;
    return kPMNoError;
}

OSStatus PMCreatePageFormat(PMPageFormat *pageFormat) {
    if (!pageFormat) {
        return kPMInvalidParameter;
    }
    PMPaper def_paper = pm_create_default_letter_paper();
    if (!def_paper) {
        return kPMAllocationFailure;
    }
    OSStatus st = PMCreatePageFormatWithPMPaper(pageFormat, def_paper);
    CFRelease(def_paper);
    return st;
}

OSStatus PMCopyPageFormat(PMPageFormat formatSrc, PMPageFormat formatDest) {
    if (!pm_is_page_format(formatSrc) || !pm_is_page_format(formatDest)) {
        return kPMInvalidPageFormat;
    }
    if (formatSrc == formatDest) {
        return kPMNoError;
    }
    PMPaper new_paper = formatSrc->paper ? (PMPaper)(uintptr_t)CFRetain(formatSrc->paper) : NULL;
    if (formatDest->paper) {
        CFRelease(formatDest->paper);
    }
    formatDest->paper = new_paper;
    formatDest->orientation = formatSrc->orientation;
    formatDest->adjustedPageRect = formatSrc->adjustedPageRect;
    formatDest->adjustedPaperRect = formatSrc->adjustedPaperRect;
    return kPMNoError;
}

OSStatus PMGetPageFormatPaper(PMPageFormat format, PMPaper *paper) {
    if (!pm_is_page_format(format)) {
        return kPMInvalidPageFormat;
    }
    if (!paper) {
        return kPMInvalidParameter;
    }
    *paper = format->paper;
    return kPMNoError;
}

OSStatus PMGetAdjustedPageRect(PMPageFormat pageFormat, PMRect *pageRect) {
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    if (!pageRect) {
        return kPMInvalidParameter;
    }
    *pageRect = pageFormat->adjustedPageRect;
    return kPMNoError;
}

OSStatus PMGetAdjustedPaperRect(PMPageFormat pageFormat, PMRect *paperRect) {
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    if (!paperRect) {
        return kPMInvalidParameter;
    }
    *paperRect = pageFormat->adjustedPaperRect;
    return kPMNoError;
}

OSStatus PMGetOrientation(PMPageFormat pageFormat, PMOrientation *orientation) {
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    if (!orientation) {
        return kPMInvalidParameter;
    }
    *orientation = pageFormat->orientation;
    return kPMNoError;
}

OSStatus PMSetOrientation(PMPageFormat pageFormat, PMOrientation orientation, Boolean lock) {
    (void)lock;
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    if (orientation < kPMPortrait || orientation > kPMReverseLandscape) {
        return kPMValueOutOfRange;
    }
    pageFormat->orientation = orientation;
    return kPMNoError;
}

OSStatus PMPageFormatCreateDataRepresentation(PMPageFormat pageFormat,
                                              CFDataRef *data,
                                              PMDataFormat format) {
    (void)format;
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    if (!data) {
        return kPMInvalidParameter;
    }
    *data = NULL;

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 12, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) {
        return kPMAllocationFailure;
    }

    pm_dict_set_u32(dict, CFSTR("orientation"), (UInt32)pageFormat->orientation);
    if (pageFormat->paper) {
        pm_dict_set_double(dict, CFSTR("paperWidth"), pageFormat->paper->width);
        pm_dict_set_double(dict, CFSTR("paperHeight"), pageFormat->paper->height);
        pm_dict_set_double(dict, CFSTR("marginTop"), pageFormat->paper->margins.top);
        pm_dict_set_double(dict, CFSTR("marginLeft"), pageFormat->paper->margins.left);
        pm_dict_set_double(dict, CFSTR("marginBottom"), pageFormat->paper->margins.bottom);
        pm_dict_set_double(dict, CFSTR("marginRight"), pageFormat->paper->margins.right);
        if (pageFormat->paper->id) {
            CFDictionarySetValue(dict, CFSTR("paperID"), pageFormat->paper->id);
        }
        if (pageFormat->paper->name) {
            CFDictionarySetValue(dict, CFSTR("paperName"), pageFormat->paper->name);
        }
        if (pageFormat->paper->ppdName) {
            CFDictionarySetValue(dict, CFSTR("ppdName"), pageFormat->paper->ppdName);
        }
    }

    CFDataRef plist = CFPropertyListCreateData(
        kCFAllocatorDefault, dict, kCFPropertyListXMLFormat_v1_0, 0, NULL);
    CFRelease(dict);
    if (!plist) {
        return kPMGeneralError;
    }
    *data = plist;
    return kPMNoError;
}

OSStatus PMPageFormatCreateWithDataRepresentation(CFDataRef data, PMPageFormat *pageFormat) {
    if (!data || !pageFormat) {
        return kPMInvalidParameter;
    }
    *pageFormat = NULL;

    CFPropertyListRef pl = CFPropertyListCreateWithData(
        kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
    if (!pl || CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
        if (pl) {
            CFRelease(pl);
        }
        return kPMXMLParseError;
    }
    CFDictionaryRef dict = (CFDictionaryRef)pl;

    double w = 612.0, h = 792.0;
    PMPaperMargins m = { 36.0, 18.0, 36.0, 18.0 };
    pm_dict_get_double(dict, CFSTR("paperWidth"), &w);
    pm_dict_get_double(dict, CFSTR("paperHeight"), &h);
    pm_dict_get_double(dict, CFSTR("marginTop"), &m.top);
    pm_dict_get_double(dict, CFSTR("marginLeft"), &m.left);
    pm_dict_get_double(dict, CFSTR("marginBottom"), &m.bottom);
    pm_dict_get_double(dict, CFSTR("marginRight"), &m.right);

    CFStringRef pid = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("paperID"));
    if (pid && CFGetTypeID(pid) != CFStringGetTypeID()) pid = NULL;
    CFStringRef pname = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("paperName"));
    if (pname && CFGetTypeID(pname) != CFStringGetTypeID()) pname = NULL;
    CFStringRef ppd = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("ppdName"));
    if (ppd && CFGetTypeID(ppd) != CFStringGetTypeID()) ppd = NULL;

    PMPaper paper = pm_paper_alloc(pid, pname, ppd, w, h, &m);
    if (!paper) {
        CFRelease(dict);
        return kPMAllocationFailure;
    }

    PMPageFormat pf = NULL;
    OSStatus st = PMCreatePageFormatWithPMPaper(&pf, paper);
    CFRelease(paper);
    if (st != kPMNoError) {
        CFRelease(dict);
        return st;
    }

    UInt32 orient = kPMPortrait;
    if (pm_dict_get_u32(dict, CFSTR("orientation"), &orient) &&
        orient >= kPMPortrait && orient <= kPMReverseLandscape) {
        pf->orientation = (PMOrientation)orient;
    }
    pm_recompute_rects(pf);
    CFRelease(dict);
    *pageFormat = pf;
    return kPMNoError;
}

/* ============================================================================
 * PMPrintSettings APIs
 * ============================================================================ */

OSStatus PMCreatePrintSettings(PMPrintSettings *printSettings) {
    if (!printSettings) {
        return kPMInvalidParameter;
    }
    *printSettings = NULL;
    pm_ensure_types();
    struct OpaquePMPrintSettings *ps =
        (struct OpaquePMPrintSettings *)(uintptr_t)_CFRuntimeCreateInstance(
            kCFAllocatorDefault, g_pm_print_settings_tid,
            sizeof(struct OpaquePMPrintSettings) - sizeof(CFRuntimeBase), NULL);
    if (!ps) {
        return kPMAllocationFailure;
    }
    ps->values = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!ps->values) {
        CFRelease(ps);
        return kPMAllocationFailure;
    }
    pm_settings_reset_defaults(ps);
    *printSettings = (PMPrintSettings)ps;
    return kPMNoError;
}

static void pm_copy_dict_applier(const void *key, const void *value, void *context) {
    CFMutableDictionaryRef dst = (CFMutableDictionaryRef)context;
    CFDictionarySetValue(dst, key, value);
}

OSStatus PMCopyPrintSettings(PMPrintSettings settingSrc, PMPrintSettings settingDest) {
    if (!pm_is_print_settings(settingSrc) || !pm_is_print_settings(settingDest)) {
        return kPMInvalidPrintSettings;
    }
    if (settingSrc == settingDest) {
        return kPMNoError;
    }

    if (settingDest->jobName) {
        CFRelease(settingDest->jobName);
        settingDest->jobName = NULL;
    }
    if (settingSrc->jobName) {
        settingDest->jobName = CFStringCreateCopy(kCFAllocatorDefault, settingSrc->jobName);
    }

    if (settingDest->destFormat) {
        CFRelease(settingDest->destFormat);
        settingDest->destFormat = NULL;
    }
    if (settingSrc->destFormat) {
        settingDest->destFormat = CFStringCreateCopy(kCFAllocatorDefault, settingSrc->destFormat);
    }

    if (settingDest->destLocation) {
        CFRelease(settingDest->destLocation);
        settingDest->destLocation = NULL;
    }
    if (settingSrc->destLocation) {
        settingDest->destLocation = (CFURLRef)CFRetain(settingSrc->destLocation);
    }

    settingDest->copies = settingSrc->copies;
    settingDest->collate = settingSrc->collate;
    settingDest->duplex = settingSrc->duplex;
    settingDest->firstPage = settingSrc->firstPage;
    settingDest->lastPage = settingSrc->lastPage;
    settingDest->destType = settingSrc->destType;
    settingDest->outputResolution = settingSrc->outputResolution;

    CFDictionaryRemoveAllValues(settingDest->values);
    CFDictionaryApplyFunction(settingSrc->values, pm_copy_dict_applier, settingDest->values);
    return kPMNoError;
}

OSStatus PMPrintSettingsSetJobName(PMPrintSettings printSettings, CFStringRef name) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (printSettings->jobName) {
        CFRelease(printSettings->jobName);
        printSettings->jobName = NULL;
    }
    if (name) {
        printSettings->jobName = CFStringCreateCopy(kCFAllocatorDefault, name);
    }
    return kPMNoError;
}

OSStatus PMPrintSettingsGetJobName(PMPrintSettings printSettings, CFStringRef *name) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!name) {
        return kPMInvalidParameter;
    }
    *name = printSettings->jobName ? printSettings->jobName : CFSTR("");
    return kPMNoError;
}

OSStatus PMPrintSettingsSetValue(PMPrintSettings printSettings,
                                 CFStringRef key,
                                 CFTypeRef value,
                                 Boolean locked) {
    (void)locked;
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!key) {
        return kPMInvalidParameter;
    }
    if (value) {
        CFDictionarySetValue(printSettings->values, key, value);
    } else {
        CFDictionaryRemoveValue(printSettings->values, key);
    }
    return kPMNoError;
}

OSStatus PMPrintSettingsGetValue(PMPrintSettings printSettings,
                                 CFStringRef key,
                                 CFTypeRef *value) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!key || !value) {
        return kPMInvalidParameter;
    }
    CFTypeRef found = CFDictionaryGetValue(printSettings->values, key);
    if (!found) {
        *value = NULL;
        return kPMKeyNotFound;
    }
    *value = found;
    return kPMNoError;
}

OSStatus PMSetCopies(PMPrintSettings printSettings, UInt32 copies, Boolean lock) {
    (void)lock;
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (copies == 0) {
        return kPMValueOutOfRange;
    }
    printSettings->copies = copies;
    return kPMNoError;
}

OSStatus PMGetCopies(PMPrintSettings printSettings, UInt32 *copies) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!copies) {
        return kPMInvalidParameter;
    }
    *copies = printSettings->copies;
    return kPMNoError;
}

OSStatus PMSetCollate(PMPrintSettings printSettings, Boolean collate) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    printSettings->collate = collate ? true : false;
    return kPMNoError;
}

OSStatus PMGetCollate(PMPrintSettings printSettings, Boolean *collate) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!collate) {
        return kPMInvalidParameter;
    }
    *collate = printSettings->collate;
    return kPMNoError;
}

OSStatus PMSetDuplex(PMPrintSettings printSettings, PMDuplexMode duplexSetting) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (duplexSetting < kPMDuplexNone || duplexSetting > kPMSimplexTumble) {
        return kPMValueOutOfRange;
    }
    printSettings->duplex = duplexSetting;
    return kPMNoError;
}

OSStatus PMGetDuplex(PMPrintSettings printSettings, PMDuplexMode *duplexSetting) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!duplexSetting) {
        return kPMInvalidParameter;
    }
    *duplexSetting = printSettings->duplex;
    return kPMNoError;
}

OSStatus PMSetFirstPage(PMPrintSettings printSettings, UInt32 first, Boolean lock) {
    (void)lock;
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (first == 0) {
        return kPMValueOutOfRange;
    }
    printSettings->firstPage = first;
    return kPMNoError;
}

OSStatus PMGetFirstPage(PMPrintSettings printSettings, UInt32 *first) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!first) {
        return kPMInvalidParameter;
    }
    *first = printSettings->firstPage;
    return kPMNoError;
}

OSStatus PMSetLastPage(PMPrintSettings printSettings, UInt32 last, Boolean lock) {
    (void)lock;
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (last == 0) {
        return kPMValueOutOfRange;
    }
    printSettings->lastPage = last;
    return kPMNoError;
}

OSStatus PMGetLastPage(PMPrintSettings printSettings, UInt32 *last) {
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!last) {
        return kPMInvalidParameter;
    }
    *last = printSettings->lastPage;
    return kPMNoError;
}

OSStatus PMPrintSettingsCreateDataRepresentation(PMPrintSettings printSettings,
                                                 CFDataRef *data,
                                                 PMDataFormat format) {
    (void)format;
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!data) {
        return kPMInvalidParameter;
    }
    *data = NULL;

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 16, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) {
        return kPMAllocationFailure;
    }

    if (printSettings->jobName) {
        CFDictionarySetValue(dict, CFSTR("jobName"), printSettings->jobName);
    }
    pm_dict_set_u32(dict, CFSTR("copies"), printSettings->copies);
    CFDictionarySetValue(dict, CFSTR("collate"),
                         printSettings->collate ? kCFBooleanTrue : kCFBooleanFalse);
    pm_dict_set_u32(dict, CFSTR("duplex"), (UInt32)printSettings->duplex);
    pm_dict_set_u32(dict, CFSTR("firstPage"), printSettings->firstPage);
    pm_dict_set_u32(dict, CFSTR("lastPage"), printSettings->lastPage);
    pm_dict_set_u32(dict, CFSTR("destType"), (UInt32)printSettings->destType);
    if (printSettings->destFormat) {
        CFDictionarySetValue(dict, CFSTR("destFormat"), printSettings->destFormat);
    }
    if (printSettings->destLocation) {
        CFStringRef urlStr = CFURLGetString(printSettings->destLocation);
        if (urlStr) {
            CFDictionarySetValue(dict, CFSTR("destLocation"), urlStr);
        }
    }
    pm_dict_set_double(dict, CFSTR("outputResH"), printSettings->outputResolution.hRes);
    pm_dict_set_double(dict, CFSTR("outputResV"), printSettings->outputResolution.vRes);
    if (printSettings->values && CFDictionaryGetCount(printSettings->values) > 0) {
        CFDictionarySetValue(dict, CFSTR("values"), printSettings->values);
    }

    CFDataRef plist = CFPropertyListCreateData(
        kCFAllocatorDefault, dict, kCFPropertyListXMLFormat_v1_0, 0, NULL);
    CFRelease(dict);
    if (!plist) {
        return kPMGeneralError;
    }
    *data = plist;
    return kPMNoError;
}

OSStatus PMPrintSettingsCreateWithDataRepresentation(CFDataRef data,
                                                     PMPrintSettings *printSettings) {
    if (!data || !printSettings) {
        return kPMInvalidParameter;
    }
    *printSettings = NULL;

    CFPropertyListRef pl = CFPropertyListCreateWithData(
        kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
    if (!pl || CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
        if (pl) {
            CFRelease(pl);
        }
        return kPMXMLParseError;
    }
    CFDictionaryRef dict = (CFDictionaryRef)pl;

    PMPrintSettings ps = NULL;
    OSStatus st = PMCreatePrintSettings(&ps);
    if (st != kPMNoError) {
        CFRelease(dict);
        return st;
    }

    CFStringRef jn = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("jobName"));
    if (jn && CFGetTypeID(jn) == CFStringGetTypeID()) {
        PMPrintSettingsSetJobName(ps, jn);
    }
    UInt32 u = 0;
    if (pm_dict_get_u32(dict, CFSTR("copies"), &u) && u > 0) {
        ps->copies = u;
    }
    CFTypeRef col = CFDictionaryGetValue(dict, CFSTR("collate"));
    if (col && CFGetTypeID(col) == CFBooleanGetTypeID()) {
        ps->collate = CFBooleanGetValue((CFBooleanRef)col);
    }
    if (pm_dict_get_u32(dict, CFSTR("duplex"), &u) &&
        u >= kPMDuplexNone && u <= kPMSimplexTumble) {
        ps->duplex = (PMDuplexMode)u;
    }
    if (pm_dict_get_u32(dict, CFSTR("firstPage"), &u) && u > 0) {
        ps->firstPage = u;
    }
    if (pm_dict_get_u32(dict, CFSTR("lastPage"), &u) && u > 0) {
        ps->lastPage = u;
    }
    if (pm_dict_get_u32(dict, CFSTR("destType"), &u)) {
        ps->destType = (PMDestinationType)u;
    }
    CFStringRef df = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("destFormat"));
    if (df && CFGetTypeID(df) == CFStringGetTypeID()) {
        if (ps->destFormat) {
            CFRelease(ps->destFormat);
        }
        ps->destFormat = CFStringCreateCopy(kCFAllocatorDefault, df);
    }
    CFStringRef dl = (CFStringRef)CFDictionaryGetValue(dict, CFSTR("destLocation"));
    if (dl && CFGetTypeID(dl) == CFStringGetTypeID()) {
        ps->destLocation = CFURLCreateWithString(kCFAllocatorDefault, dl, NULL);
    }
    pm_dict_get_double(dict, CFSTR("outputResH"), &ps->outputResolution.hRes);
    pm_dict_get_double(dict, CFSTR("outputResV"), &ps->outputResolution.vRes);

    CFDictionaryRef vals = (CFDictionaryRef)CFDictionaryGetValue(dict, CFSTR("values"));
    if (vals && CFGetTypeID(vals) == CFDictionaryGetTypeID()) {
        CFDictionaryApplyFunction(vals, pm_copy_dict_applier, ps->values);
    }

    CFRelease(dict);
    *printSettings = ps;
    return kPMNoError;
}

/* ============================================================================
 * PMPrinter APIs
 * ============================================================================ */

PMPrinter PMPrinterCreateFromPrinterID(CFStringRef printerID) {
    if (!printerID) {
        return NULL;
    }
    pm_ensure_types();
    struct OpaquePMPrinter *pr = (struct OpaquePMPrinter *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, g_pm_printer_tid,
        sizeof(struct OpaquePMPrinter) - sizeof(CFRuntimeBase), NULL);
    if (!pr) {
        return NULL;
    }
    pr->printerID = CFStringCreateCopy(kCFAllocatorDefault, printerID);
    pr->resolutions[0].hRes = 300.0;
    pr->resolutions[0].vRes = 300.0;
    pr->resolutions[1].hRes = 600.0;
    pr->resolutions[1].vRes = 600.0;
    pr->resolutionCount = 2;

    PMPaperMargins m = { 36.0, 18.0, 36.0, 18.0 };
    PMPaper letter = pm_paper_alloc(CFSTR("na-letter"), CFSTR("US Letter"), CFSTR("Letter"),
                                    612.0, 792.0, &m);
    PMPaper a4 = pm_paper_alloc(CFSTR("iso-a4"), CFSTR("A4"), CFSTR("A4"),
                                595.28, 841.89, &m);
    PMPaper legal = pm_paper_alloc(CFSTR("na-legal"), CFSTR("US Legal"), CFSTR("Legal"),
                                   612.0, 1008.0, &m);

    const void *papers[3] = { letter, a4, legal };
    CFIndex cnt = 0;
    const void *valid[3];
    for (int i = 0; i < 3; i++) {
        if (papers[i]) {
            valid[cnt++] = papers[i];
        }
    }
    pr->paperList = CFArrayCreate(kCFAllocatorDefault, valid, cnt, &kCFTypeArrayCallBacks);
    for (int i = 0; i < 3; i++) {
        if (papers[i]) {
            CFRelease(papers[i]);
        }
    }
    return (PMPrinter)pr;
}

CFStringRef PMPrinterGetID(PMPrinter printer) {
    if (!pm_is_printer(printer)) {
        return NULL;
    }
    return printer->printerID;
}

OSStatus PMPrinterGetPaperList(PMPrinter printer, CFArrayRef *paperList) {
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (!paperList) {
        return kPMInvalidParameter;
    }
    *paperList = printer->paperList;
    return kPMNoError;
}

OSStatus PMPrinterGetPrinterResolutionCount(PMPrinter printer, UInt32 *countP) {
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (!countP) {
        return kPMInvalidParameter;
    }
    *countP = printer->resolutionCount;
    return kPMNoError;
}

OSStatus PMPrinterGetIndexedPrinterResolution(PMPrinter printer,
                                             UInt32 index,
                                             PMResolution *resolutionP) {
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (!resolutionP) {
        return kPMInvalidParameter;
    }
    /* Apple PrintCore uses 1-based indexing for PMPrinterGetIndexedPrinterResolution. */
    if (index < 1 || index > printer->resolutionCount) {
        return kPMValueOutOfRange;
    }
    *resolutionP = printer->resolutions[index - 1];
    return kPMNoError;
}

OSStatus PMPrinterSetOutputResolution(PMPrinter printer,
                                      PMPrintSettings printSettings,
                                      const PMResolution *resolutionP) {
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!resolutionP || resolutionP->hRes <= 0.0 || resolutionP->vRes <= 0.0) {
        return kPMInvalidParameter;
    }
    printSettings->outputResolution = *resolutionP;
    return kPMNoError;
}

OSStatus PMPrinterGetOutputResolution(PMPrinter printer,
                                      PMPrintSettings printSettings,
                                      PMResolution *resolutionP) {
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!resolutionP) {
        return kPMInvalidParameter;
    }
    *resolutionP = printSettings->outputResolution;
    return kPMNoError;
}

OSStatus PMPrinterPrintWithFile(PMPrinter printer,
                                PMPrintSettings settings,
                                PMPageFormat format,
                                CFStringRef mimeType,
                                CFURLRef fileURL) {
    (void)format;
    (void)mimeType;
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (!pm_is_print_settings(settings)) {
        return kPMInvalidPrintSettings;
    }
    if (!fileURL) {
        return kPMInvalidParameter;
    }

    char src_path[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(fileURL, true, (UInt8 *)src_path, sizeof(src_path))) {
        return kPMInvalidParameter;
    }
    struct stat st;
    if (stat(src_path, &st) != 0) {
        return kPMFileOrDirOperationFailed;
    }

    if (settings->destType == kPMDestinationFile && settings->destLocation != NULL) {
        char dst_path[PATH_MAX];
        if (!CFURLGetFileSystemRepresentation(settings->destLocation, true,
                                              (UInt8 *)dst_path, sizeof(dst_path))) {
            return kPMInvalidParameter;
        }
        if (strcmp(src_path, dst_path) != 0) {
            if (pm_copy_file(src_path, dst_path) != 0) {
                return kPMFileOrDirOperationFailed;
            }
        }
    }
    return kPMNoError;
}

/* ============================================================================
 * PMPrintSession & Real CoreGraphics PDF Rendering APIs
 * ============================================================================ */

OSStatus PMCreateSession(PMPrintSession *printSession) {
    if (!printSession) {
        return kPMInvalidParameter;
    }
    *printSession = NULL;
    pm_ensure_types();
    struct OpaquePMPrintSession *s =
        (struct OpaquePMPrintSession *)(uintptr_t)_CFRuntimeCreateInstance(
            kCFAllocatorDefault, g_pm_session_tid,
            sizeof(struct OpaquePMPrintSession) - sizeof(CFRuntimeBase), NULL);
    if (!s) {
        return kPMAllocationFailure;
    }
    s->currentPrinter = PMPrinterCreateFromPrinterID(CFSTR("EdenOS_PDF_Printer"));
    *printSession = (PMPrintSession)s;
    return kPMNoError;
}

OSStatus PMSessionDefaultPageFormat(PMPrintSession printSession, PMPageFormat pageFormat) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    PMPaper def_paper = pm_create_default_letter_paper();
    if (!def_paper) {
        return kPMAllocationFailure;
    }
    if (pageFormat->paper) {
        CFRelease(pageFormat->paper);
    }
    pageFormat->paper = def_paper;
    pageFormat->orientation = kPMPortrait;
    pm_recompute_rects(pageFormat);
    return kPMNoError;
}

OSStatus PMSessionDefaultPrintSettings(PMPrintSession printSession, PMPrintSettings printSettings) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    pm_settings_reset_defaults(printSettings);
    return kPMNoError;
}

OSStatus PMSessionGetCurrentPrinter(PMPrintSession printSession, PMPrinter *currentPrinter) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!currentPrinter) {
        return kPMInvalidParameter;
    }
    if (!printSession->currentPrinter) {
        printSession->currentPrinter = PMPrinterCreateFromPrinterID(CFSTR("EdenOS_PDF_Printer"));
    }
    *currentPrinter = printSession->currentPrinter;
    return printSession->currentPrinter ? kPMNoError : kPMNoDefaultPrinter;
}

OSStatus PMSessionSetCurrentPMPrinter(PMPrintSession session, PMPrinter printer) {
    if (!pm_is_session(session)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_printer(printer)) {
        return kPMInvalidPrinter;
    }
    if (session->currentPrinter != printer) {
        CFRetain(printer);
        if (session->currentPrinter) {
            CFRelease(session->currentPrinter);
        }
        session->currentPrinter = printer;
    }
    return kPMNoError;
}

OSStatus PMSessionSetDestination(PMPrintSession printSession,
                                 PMPrintSettings printSettings,
                                 PMDestinationType destType,
                                 CFStringRef destFormat,
                                 CFURLRef destLocation) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (destType == kPMDestinationFile && !destLocation) {
        return kPMInvalidParameter;
    }

    printSettings->destType = destType;
    if (printSettings->destFormat) {
        CFRelease(printSettings->destFormat);
        printSettings->destFormat = NULL;
    }
    if (destFormat) {
        printSettings->destFormat = CFStringCreateCopy(kCFAllocatorDefault, destFormat);
    } else {
        printSettings->destFormat = CFStringCreateCopy(kCFAllocatorDefault, kPMDocumentFormatPDF);
    }

    if (printSettings->destLocation) {
        CFRelease(printSettings->destLocation);
        printSettings->destLocation = NULL;
    }
    if (destLocation) {
        printSettings->destLocation = (CFURLRef)CFRetain(destLocation);
    }
    return kPMNoError;
}

OSStatus PMSessionGetDestinationType(PMPrintSession printSession,
                                     PMPrintSettings printSettings,
                                     PMDestinationType *destTypeP) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!destTypeP) {
        return kPMInvalidParameter;
    }
    *destTypeP = printSettings->destType;
    return kPMNoError;
}

OSStatus PMSessionCopyDestinationFormat(PMPrintSession printSession,
                                        PMPrintSettings printSettings,
                                        CFStringRef *destFormatP) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!destFormatP) {
        return kPMInvalidParameter;
    }
    if (printSettings->destFormat) {
        *destFormatP = CFStringCreateCopy(kCFAllocatorDefault, printSettings->destFormat);
    } else {
        *destFormatP = NULL;
    }
    return kPMNoError;
}

OSStatus PMSessionCopyDestinationLocation(PMPrintSession printSession,
                                          PMPrintSettings printSettings,
                                          CFURLRef *destLocationP) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!destLocationP) {
        return kPMInvalidParameter;
    }
    if (printSettings->destLocation) {
        *destLocationP = (CFURLRef)CFRetain(printSettings->destLocation);
    } else {
        *destLocationP = NULL;
    }
    return kPMNoError;
}

OSStatus PMSessionValidatePageFormat(PMPrintSession printSession,
                                     PMPageFormat pageFormat,
                                     Boolean *changed) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    pm_recompute_rects(pageFormat);
    if (changed) {
        *changed = false;
    }
    return kPMNoError;
}

OSStatus PMSessionValidatePrintSettings(PMPrintSession printSession,
                                        PMPrintSettings printSettings,
                                        Boolean *changed) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    Boolean did_change = false;
    if (printSettings->copies == 0) {
        printSettings->copies = 1;
        did_change = true;
    }
    if (printSettings->firstPage == 0) {
        printSettings->firstPage = 1;
        did_change = true;
    }
    if (changed) {
        *changed = did_change;
    }
    return kPMNoError;
}

static CGRect pm_mediabox_from_page_format(PMPageFormat pf, const PMRect *pageFrame) {
    if (pageFrame) {
        double w = pageFrame->right - pageFrame->left;
        double h = pageFrame->bottom - pageFrame->top;
        if (w > 0.0 && h > 0.0) {
            return CGRectMake(0.0, 0.0, w, h);
        }
    }
    if (pm_is_page_format(pf)) {
        double w = pf->adjustedPaperRect.right - pf->adjustedPaperRect.left;
        double h = pf->adjustedPaperRect.bottom - pf->adjustedPaperRect.top;
        if (w > 0.0 && h > 0.0) {
            return CGRectMake(0.0, 0.0, w, h);
        }
    }
    return CGRectMake(0.0, 0.0, 612.0, 792.0);
}

OSStatus PMSessionBeginCGDocumentNoDialog(PMPrintSession printSession,
                                          PMPrintSettings printSettings,
                                          PMPageFormat pageFormat) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!pm_is_print_settings(printSettings)) {
        return kPMInvalidPrintSettings;
    }
    if (!pm_is_page_format(pageFormat)) {
        return kPMInvalidPageFormat;
    }
    if (printSession->inDocument) {
        return kPMOutOfScope;
    }

    pm_recompute_rects(pageFormat);
    CGRect mediaBox = pm_mediabox_from_page_format(pageFormat, NULL);

    CFMutableDictionaryRef auxInfo = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (auxInfo && printSettings->jobName) {
        CFDictionarySetValue(auxInfo, kCGPDFContextTitle, printSettings->jobName);
    }

    CGContextRef ctx = NULL;
    if (printSettings->destType == kPMDestinationFile && printSettings->destLocation != NULL) {
        ctx = CGPDFContextCreateWithURL(printSettings->destLocation, &mediaBox, auxInfo);
    } else if (printSettings->destLocation != NULL) {
        ctx = CGPDFContextCreateWithURL(printSettings->destLocation, &mediaBox, auxInfo);
    } else {
        CFMutableDataRef data = CFDataCreateMutable(kCFAllocatorDefault, 0);
        if (data) {
            CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData(data);
            if (consumer) {
                ctx = CGPDFContextCreate(consumer, &mediaBox, auxInfo);
                CGDataConsumerRelease(consumer);
            }
            if (ctx) {
                printSession->fallbackPdfData = data;
            } else {
                CFRelease(data);
            }
        }
    }

    if (auxInfo) {
        CFRelease(auxInfo);
    }
    if (!ctx) {
        return kPMFileOrDirOperationFailed;
    }

    printSession->pdfContext = ctx;
    printSession->activeSettings = (PMPrintSettings)(uintptr_t)CFRetain(printSettings);
    printSession->activePageFormat = (PMPageFormat)(uintptr_t)CFRetain(pageFormat);
    printSession->inDocument = true;
    printSession->inPage = false;
    return kPMNoError;
}

OSStatus PMSessionBeginPageNoDialog(PMPrintSession printSession,
                                    PMPageFormat pageFormat,
                                    const PMRect *pageFrame) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!printSession->inDocument || printSession->inPage || !printSession->pdfContext) {
        return kPMOutOfScope;
    }

    PMPageFormat pf = pageFormat ? pageFormat : printSession->activePageFormat;
    CGRect box = pm_mediabox_from_page_format(pf, pageFrame);

    CFMutableDictionaryRef pageInfo = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (pageInfo) {
        CFDataRef boxData = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)&box, sizeof(CGRect));
        if (boxData) {
            CFDictionarySetValue(pageInfo, kCGPDFContextMediaBox, boxData);
            CFRelease(boxData);
        }
    }

    CGPDFContextBeginPage(printSession->pdfContext, pageInfo);
    if (pageInfo) {
        CFRelease(pageInfo);
    }
    printSession->inPage = true;
    return kPMNoError;
}

OSStatus PMSessionGetCGGraphicsContext(PMPrintSession printSession, CGContextRef *context) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!context) {
        return kPMInvalidParameter;
    }
    if (!printSession->inDocument || !printSession->pdfContext) {
        *context = NULL;
        return kPMOutOfScope;
    }
    *context = printSession->pdfContext;
    return kPMNoError;
}

OSStatus PMSessionEndPageNoDialog(PMPrintSession printSession) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!printSession->inDocument || !printSession->inPage || !printSession->pdfContext) {
        return kPMOutOfScope;
    }
    CGPDFContextEndPage(printSession->pdfContext);
    printSession->inPage = false;
    return kPMNoError;
}

OSStatus PMSessionEndDocumentNoDialog(PMPrintSession printSession) {
    if (!pm_is_session(printSession)) {
        return kPMInvalidPrintSession;
    }
    if (!printSession->inDocument || !printSession->pdfContext) {
        return kPMOutOfScope;
    }
    if (printSession->inPage) {
        CGPDFContextEndPage(printSession->pdfContext);
        printSession->inPage = false;
    }
    CGPDFContextClose(printSession->pdfContext);
    CGContextRelease(printSession->pdfContext);
    printSession->pdfContext = NULL;

    if (printSession->fallbackPdfData) {
        CFRelease(printSession->fallbackPdfData);
        printSession->fallbackPdfData = NULL;
    }
    if (printSession->activeSettings) {
        CFRelease(printSession->activeSettings);
        printSession->activeSettings = NULL;
    }
    if (printSession->activePageFormat) {
        CFRelease(printSession->activePageFormat);
        printSession->activePageFormat = NULL;
    }
    printSession->inDocument = false;
    return kPMNoError;
}

OSStatus PMWorkflowSubmitPDFWithSettings(CFURLRef workflowItem,
                                         PMPrintSettings settings,
                                         CFURLRef pdfFile) {
    if (!workflowItem || !pdfFile) {
        return kPMInvalidParameter;
    }
    if (!pm_is_print_settings(settings)) {
        return kPMInvalidPrintSettings;
    }
    char pdf_path[PATH_MAX];
    if (!CFURLGetFileSystemRepresentation(pdfFile, true, (UInt8 *)pdf_path, sizeof(pdf_path))) {
        return kPMInvalidParameter;
    }
    struct stat st;
    if (stat(pdf_path, &st) != 0) {
        return kPMFileOrDirOperationFailed;
    }
    return kPMNoError;
}
