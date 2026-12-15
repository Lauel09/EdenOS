/* SPDX-License-Identifier: MPL-2.0 */
/* F92 metadata path/tag probe: same source on host Mac and guest.
   Every output line starts with "F92 ". Host-crash paths (nested
   RemoveTagWithPath, CopyTagMatchingImageProperty with NULL metadata,
   TagCreate with NULL prefix) are deliberately not probed. */
#import <ImageIO/ImageIO.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <sys/wait.h>

#define RUN_CASE(label, fn) do { \
    emit("F92 MARK %s", label); fflush(stdout); \
    pid_t _p = fork(); \
    if (_p == 0) { fn(); fflush(stdout); _exit(0); } \
    int _st = 0; waitpid(_p, &_st, 0); \
    if (!WIFEXITED(_st) || WEXITSTATUS(_st) != 0) \
        emit("F92 CRASH %s sig=%d rc=%d", label, WIFSIGNALED(_st) ? WTERMSIG(_st) : 0, WIFEXITED(_st) ? WEXITSTATUS(_st) : -1); \
} while (0)

static void emit(const char *fmt, ...)
{
    char buf[8192]; va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s\n", buf); fflush(stdout);
}
static void pcs(CFStringRef s, char *o, size_t n) { o[0] = 0; if (s) CFStringGetCString(s, o, n, kCFStringEncodingUTF8); }
static CFStringRef S(const char *s) { return CFStringCreateWithCString(NULL, s, kCFStringEncodingUTF8); }
static void esc(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 3 < n; i++) {
        if (in[i] == '\n') { out[o++] = '\\'; out[o++] = 'n'; }
        else if (in[i] == '\t') { out[o++] = '\\'; out[o++] = 't'; }
        else if (in[i] == '\r') { out[o++] = '\\'; out[o++] = 'r'; }
        else out[o++] = in[i];
    }
    out[o] = 0;
}
static int cmpstr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* flat tag: ns|prefix|name|t=N|value|q=quals ; value S:/N:/B:/NULL/A[]/D{} */
static void flatval(CFTypeRef v, char *o, size_t n);
static void flattag(CGImageMetadataTagRef t, char *o, size_t n);
static void flatval(CFTypeRef v, char *o, size_t n)
{
    if (!v) { snprintf(o, n, "NULL"); return; }
    CFTypeID id = CFGetTypeID(v);
    if (id == CGImageMetadataTagGetTypeID()) { flattag((CGImageMetadataTagRef)v, o, n); return; }
    if (id == CFStringGetTypeID()) { char b[1024], e[2048]; pcs((CFStringRef)v, b, sizeof b); esc(b, e, sizeof e); snprintf(o, n, "S:%s", e); return; }
    if (id == CFBooleanGetTypeID()) { snprintf(o, n, "B:%d", (int)CFBooleanGetValue((CFBooleanRef)v)); return; }
    if (id == CFNumberGetTypeID()) { double d = 0; CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, &d); snprintf(o, n, "N:%g", d); return; }
    if (id == CFArrayGetTypeID()) {
        CFIndex c = CFArrayGetCount((CFArrayRef)v);
        size_t oo = snprintf(o, n, "A(%ld)[", (long)c);
        for (CFIndex i = 0; i < c && oo < n - 4; i++) {
            char sub[4096];
            flatval(CFArrayGetValueAtIndex((CFArrayRef)v, i), sub, sizeof sub);
            oo += snprintf(o + oo, n - oo, "%s%s", i ? ";;" : "", sub);
        }
        if (oo < n) snprintf(o + oo, n - oo, "]");
        return;
    }
    if (id == CFDictionaryGetTypeID()) {
        CFIndex c = CFDictionaryGetCount((CFDictionaryRef)v);
        size_t oo = snprintf(o, n, "D(%ld){", (long)c);
        if (c > 0 && c <= 64) {
            CFStringRef ks[64]; CFTypeRef vs[64];
            CFDictionaryGetKeysAndValues((CFDictionaryRef)v, (const void **)ks, (const void **)vs);
            char *lines[64]; int nl = 0;
            for (CFIndex i = 0; i < c; i++) {
                char *line = malloc(8192);
                char kb[512], sub[4096];
                pcs(ks[i], kb, sizeof kb);
                flatval(vs[i], sub, sizeof sub);
                snprintf(line, 8192, "%s=%s", kb, sub);
                lines[nl++] = line;
            }
            qsort(lines, nl, sizeof(char *), cmpstr);
            for (int i = 0; i < nl && oo < n - 4; i++) { oo += snprintf(o + oo, n - oo, "%s%s", i ? ";;" : "", lines[i]); free(lines[i]); }
        }
        if (oo < n) snprintf(o + oo, n - oo, "}");
        return;
    }
    snprintf(o, n, "other%ld", (long)id);
}
static void flattag(CGImageMetadataTagRef t, char *o, size_t n)
{
    if (!t) { snprintf(o, n, "NULL"); return; }
    char ns[512], px[256], nm[512], vo[6000], qo[2000] = "NULL";
    pcs(CGImageMetadataTagCopyNamespace(t), ns, sizeof ns);
    pcs(CGImageMetadataTagCopyPrefix(t), px, sizeof px);
    pcs(CGImageMetadataTagCopyName(t), nm, sizeof nm);
    CFTypeRef v = CGImageMetadataTagCopyValue(t);
    flatval(v, vo, sizeof vo);
    if (v) CFRelease(v);
    CFArrayRef q = CGImageMetadataTagCopyQualifiers(t);
    if (q) { flatval((CFTypeRef)q, qo, sizeof qo); CFRelease(q); }
    snprintf(o, n, "%s|%s|%s|t=%ld|%s|q=%s", ns, px, nm, (long)CGImageMetadataTagGetType(t), vo, qo);
}
static void dumpsorted(const char *label, CGImageMetadataRef md)
{
    if (!md) { emit("F92 %s ntags=NULL", label); return; }
    CFArrayRef ts = CGImageMetadataCopyTags(md);
    long cnt = ts ? (long)CFArrayGetCount(ts) : -1;
    emit("F92 %s ntags=%ld", label, cnt);
    if (ts && cnt > 0) {
        char **lines = calloc(cnt, sizeof(char *));
        for (long i = 0; i < cnt; i++) {
            lines[i] = malloc(8192);
            flattag((CGImageMetadataTagRef)CFArrayGetValueAtIndex(ts, i), lines[i], 8192);
        }
        qsort(lines, cnt, sizeof(char *), cmpstr);
        for (long i = 0; i < cnt; i++) { emit("F92 %s tag %s", label, lines[i]); free(lines[i]); }
        free(lines);
    }
    if (ts) CFRelease(ts);
}
static void qtag(const char *label, CGImageMetadataRef md, CGImageMetadataTagRef par, const char *path)
{
    CGImageMetadataTagRef t = CGImageMetadataCopyTagWithPath(md, par, S(path));
    if (!t) { emit("F92 %s path=%s NULL", label, path); return; }
    char o[8192]; flattag(t, o, sizeof o);
    emit("F92 %s path=%s %s", label, path, o);
    CFRelease(t);
}
static void qstr(const char *label, CGImageMetadataRef md, CGImageMetadataTagRef par, const char *path)
{
    CFStringRef v = CGImageMetadataCopyStringValueWithPath(md, par, S(path));
    if (!v) { emit("F92 %s path=%s NULL", label, path); return; }
    char b[1024], e[2048]; pcs(v, b, sizeof b); esc(b, e, sizeof e);
    emit("F92 %s path=%s S:%s", label, path, e);
    CFRelease(v);
}
static void setv(const char *label, CGImageMetadataRef md, CGImageMetadataTagRef par, const char *path, CFTypeRef v)
{
    emit("F92 %s setv %s=%d", label, path, (int)CGImageMetadataSetValueWithPath((CGMutableImageMetadataRef)md, par, S(path), v));
}
static void setvs(const char *label, CGImageMetadataRef md, const char *path, const char *v)
{
    CFStringRef sv = S(v);
    setv(label, md, NULL, path, sv);
    if (sv) CFRelease(sv);
}
static void setvn(const char *label, CGImageMetadataRef md, const char *path, int v)
{
    CFNumberRef nv = CFNumberCreate(NULL, kCFNumberIntType, &v);
    setv(label, md, NULL, path, nv);
    if (nv) CFRelease(nv);
}
static void dumpXmpLen(const char *label, CGImageMetadataRef md)
{
    CFDataRef d = CGImageMetadataCreateXMPData(md, NULL);
    if (!d) { emit("F92 %s xmp=NULL", label); return; }
    emit("F92 %s xmp len=%ld", label, (long)CFDataGetLength(d));
    CFRelease(d);
}
static CGImageMetadataRef fromxmp(const char *label, const char *xmp)
{
    CFDataRef d = CFDataCreate(NULL, (const UInt8 *)xmp, strlen(xmp));
    CGImageMetadataRef m = d ? CGImageMetadataCreateFromXMPData(d) : NULL;
    emit("F92 %s fromxmp nonnull=%d", label, (int)(m != NULL));
    if (d) CFRelease(d);
    return m;
}

static void c_basic(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("basic", md, "exif:Flash", "hello");
    setvn("basic", md, "tiff:Orientation", 3);
    setvn("basic", md, "xmp:Rating", 5);
    setv("basic", md, NULL, "xmp:FlagT", kCFBooleanTrue);
    setv("basic", md, NULL, "xmp:FlagF", kCFBooleanFalse);
    CFNumberRef half = CFNumberCreate(NULL, kCFNumberDoubleType, &(double){0.5});
    setv("basic", md, NULL, "xmp:Half", half); if (half) CFRelease(half);
    CFNumberRef ratio = CFNumberCreate(NULL, kCFNumberDoubleType, &(double){2.8});
    setv("basic", md, NULL, "xmp:Ratio", ratio); if (ratio) CFRelease(ratio);
    qstr("basic", md, NULL, "exif:Flash");
    qstr("basic", md, NULL, "tiff:Orientation");
    qstr("basic", md, NULL, "xmp:Ratio");
    qstr("basic", md, NULL, "exif:Missing");
    qtag("basic", md, NULL, "tiff:Orientation");
    qtag("basic", md, NULL, "exif:Missing");
    dumpsorted("basic", md);
    CFRelease(md);
}
static void c_arrays(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("arr", md, "dc:subject[0]", "alpha");
    setvs("arr", md, "dc:subject[1]", "beta");
    setvs("arr", md, "dc:subject[2]", "gamma");
    setvs("arr", md, "dc:subject[5]", "far");
    setvs("arr", md, "dc:subject[0]", "ALPHA");
    setvs("arr", md, "dc:subject[01]", "BETA");
    qtag("arr", md, NULL, "dc:subject");
    qtag("arr", md, NULL, "dc:subject[1]");
    qtag("arr", md, NULL, "dc:subject[5]");
    qstr("arr", md, NULL, "dc:subject");
    dumpsorted("arr", md);
    dumpXmpLen("arr", md);
    CFDataRef xd = CGImageMetadataCreateXMPData(md, NULL);
    CGImageMetadataRef rm = xd ? CGImageMetadataCreateFromXMPData(xd) : NULL;
    qtag("arrre", rm, NULL, "dc:subject[1]");
    qtag("arrre", rm, NULL, "dc:subject");
    if (rm) CFRelease(rm);
    if (xd) CFRelease(xd);
    CFRelease(md);
    /* gap-first creates the empty ordered tag */
    CGMutableImageMetadataRef md2 = CGImageMetadataCreateMutable();
    setvs("gap", md2, "dc:subject[1]", "one");
    qtag("gap", md2, NULL, "dc:subject");
    qtag("gap", md2, NULL, "dc:subject[0]");
    setvs("gap", md2, "dc:subject[0]", "zero");
    dumpsorted("gap", md2);
    CFRelease(md2);
}
static void c_alt(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("alt", md, "dc:description[x-default]", "english");
    setvs("alt", md, "dc:description[en]", "hello en");
    setvs("alt", md, "dc:description[de]", "hallo");
    qtag("alt", md, NULL, "dc:description");
    qtag("alt", md, NULL, "dc:description[de]");
    qtag("alt", md, NULL, "dc:description[fr]");
    qstr("alt", md, NULL, "dc:description");
    qstr("alt", md, NULL, "dc:description[de]");
    dumpsorted("alt", md);
    dumpXmpLen("alt", md);
    CFDataRef xd = CGImageMetadataCreateXMPData(md, NULL);
    CGImageMetadataRef rm = xd ? CGImageMetadataCreateFromXMPData(xd) : NULL;
    CGImageMetadataTagRef at = rm ? CGImageMetadataCopyTagWithPath(rm, NULL, S("dc:description")) : NULL;
    emit("F92 altre type=%ld", at ? (long)CGImageMetadataTagGetType(at) : -9L);
    if (at) {
        CFTypeRef av = CGImageMetadataTagCopyValue(at);
        emit("F92 altre count=%ld", (av && CFGetTypeID(av) == CFArrayGetTypeID()) ? (long)CFArrayGetCount((CFArrayRef)av) : -1L);
        if (av) CFRelease(av);
        CFRelease(at);
    }
    qstr("altre", rm, NULL, "dc:description");
    emit("F92 altre hasde=%d", (int)(CGImageMetadataCopyTagWithPath(rm, NULL, S("dc:description[de]")) != NULL));
    if (rm) CFRelease(rm);
    if (xd) CFRelease(xd);
    CFRelease(md);
}
static void c_struct(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("struct", md, "exif:Flash.Fired", "yes");
    setvn("struct", md, "exif:Flash.RedEyeMode", 2);
    setvs("struct", md, "exif:Flash.Mode", "auto");
    qtag("struct", md, NULL, "exif:Flash");
    qtag("struct", md, NULL, "exif:Flash.Fired");
    qtag("struct", md, NULL, "exif:Flash.Missing");
    CGImageMetadataTagRef par = CGImageMetadataCopyTagWithPath(md, NULL, S("exif:Flash"));
    qtag("structpar", md, par, "Fired");
    qtag("structpar", md, par, "exif:Fired");
    qtag("structpar", md, par, ".Fired");
    qstr("structpar", md, par, "Fired");
    if (par) CFRelease(par);
    dumpsorted("struct", md);
    dumpXmpLen("struct", md);
    CFDataRef xd = CGImageMetadataCreateXMPData(md, NULL);
    CGImageMetadataRef rm = xd ? CGImageMetadataCreateFromXMPData(xd) : NULL;
    qtag("structre", rm, NULL, "exif:Flash");
    qstr("structre", rm, NULL, "exif:Flash.Fired");
    if (rm) CFRelease(rm);
    if (xd) CFRelease(xd);
    CFRelease(md);
}
static void c_register(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CFErrorRef e = NULL;
    bool ok = CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/foo/"), S("foo"), &e);
    emit("F92 reg foo=%d errnull=%d", (int)ok, (int)(e == NULL));
    setvs("reg", md, "foo:bar", "baz");
    ok = CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/other/"), S("foo"), &e);
    emit("F92 reg other-as-foo=%d", (int)ok);
    setvs("reg", md, "foo:Bar", "case2");
    e = NULL;
    ok = CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/foo/"), S("foo2"), &e);
    char dom[256]; dom[0] = 0;
    long code = -99;
    if (e) { pcs(CFErrorGetDomain(e), dom, sizeof dom); code = (long)CFErrorGetCode(e); CFRelease(e); }
    emit("F92 reg foons-foo2=%d dom=%s code=%ld", (int)ok, dom, code);
    ok = CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/foo/"), S("foo"), &e);
    emit("F92 reg fooNS-foo-again=%d", (int)ok);
    setvs("reg", md, "unreg:thing", "x");
    setvs("reg", md, "Foo:bar", "x");
    setvs("reg", md, "foo:Baz", "x");
    dumpsorted("reg", md);
    dumpXmpLen("reg", md);
    CFRelease(md);
    /* error and sentinel edges on fresh metadata */
    CGMutableImageMetadataRef md2 = CGImageMetadataCreateMutable();
    e = NULL;
    ok = CGImageMetadataRegisterNamespaceForPrefix(md2, NULL, S("foo"), &e);
    dom[0] = 0; code = -99;
    if (e) { pcs(CFErrorGetDomain(e), dom, sizeof dom); code = (long)CFErrorGetCode(e); CFRelease(e); }
    emit("F92 regnullns=%d dom=%s code=%ld", (int)ok, dom, code);
    e = NULL;
    ok = CGImageMetadataRegisterNamespaceForPrefix(md2, S("http://e.com/"), NULL, &e);
    dom[0] = 0; code = -99;
    if (e) { pcs(CFErrorGetDomain(e), dom, sizeof dom); code = (long)CFErrorGetCode(e); CFRelease(e); }
    emit("F92 regnullpx=%d dom=%s code=%ld", (int)ok, dom, code);
    CFErrorRef sent = (CFErrorRef)CFSTR("sentinel");
    e = sent;
    ok = CGImageMetadataRegisterNamespaceForPrefix(md2, S("http://e.com/x/"), S("x1"), &e);
    emit("F92 regsent ok=%d untouched=%d", (int)ok, (int)(e == sent));
    ok = CGImageMetadataRegisterNamespaceForPrefix(md2, S("http://e.com/empty/"), S(""), NULL);
    emit("F92 regemptyPrefix=%d", (int)ok);
    CFRelease(md2);
}
static void damptagcreate(const char *label, CGImageMetadataTagRef t)
{
    if (!t) { emit("F92 %s NULL", label); return; }
    char o[8192]; flattag(t, o, sizeof o);
    emit("F92 %s %s", label, o);
}
static void c_tagcreate(void)
{
    CGImageMetadataTagRef tg;
    tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeString, CFNumberCreate(NULL, kCFNumberIntType, &(int){42}));
    damptagcreate("tc strnum", tg); if (tg) CFRelease(tg);
    tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeDefault, CFNumberCreate(NULL, kCFNumberDoubleType, &(double){2.5}));
    damptagcreate("tc defdnum", tg); if (tg) CFRelease(tg);
    tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeDefault, kCFBooleanTrue);
    damptagcreate("tc defbool", tg); if (tg) CFRelease(tg);
    {
        CFStringRef a[2] = {S("one"), S("two")};
        CFArrayRef av = CFArrayCreate(NULL, (const void **)a, 2, &kCFTypeArrayCallBacks);
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeString, av);
        damptagcreate("tc strarr", tg); if (tg) CFRelease(tg);
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeDefault, av);
        damptagcreate("tc defarr", tg); if (tg) CFRelease(tg);
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceDublinCore, kCGImageMetadataPrefixDublinCore, S("description"), kCGImageMetadataTypeAlternateArray, av);
        damptagcreate("tc altarr", tg); if (tg) CFRelease(tg);
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeArrayUnordered, S("notarray"));
        damptagcreate("tc unordstr", tg); if (tg) CFRelease(tg);
        if (av) CFRelease(av);
    }
    {
        CFMutableDictionaryRef dv = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(dv, S("Fired"), S("yes"));
        CFDictionarySetValue(dv, S("Mode"), S("auto"));
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeStructure, dv);
        damptagcreate("tc struct", tg); if (tg) CFRelease(tg);
        CFRelease(dv);
        CFMutableDictionaryRef dv2 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(dv2, S("Fired"), CFNumberCreate(NULL, kCFNumberIntType, &(int){1}));
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeStructure, dv2);
        damptagcreate("tc structnum", tg); if (tg) CFRelease(tg);
        CFRelease(dv2);
    }
    emit("F92 tc nullns=%d nullname=%d nullval=%d badtype=%d bogustype=%d",
         (int)(CGImageMetadataTagCreate(NULL, S("x"), S("N"), 1, S("v")) == NULL),
         (int)(CGImageMetadataTagCreate(S("http://e.com/"), S("e"), NULL, 1, S("v")) == NULL),
         (int)(CGImageMetadataTagCreate(S("http://e.com/"), S("e"), S("N"), 1, NULL) == NULL),
         (int)(CGImageMetadataTagCreate(S("http://e.com/"), S("e"), S("N"), (CGImageMetadataType)-1, S("v")) == NULL),
         (int)(CGImageMetadataTagCreate(S("http://e.com/"), S("e"), S("N"), (CGImageMetadataType)99, S("v")) == NULL));
}
static void c_settag(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CGImageMetadataTagRef tg;
    tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), kCGImageMetadataTypeString, S("on"));
    emit("F92 settag flash=%d", tg ? (int)CGImageMetadataSetTagWithPath(md, NULL, S("exif:Flash"), tg) : -1);
    if (tg) CFRelease(tg);
    {
        CFStringRef a[2] = {S("one"), S("two")};
        CFArrayRef av = CFArrayCreate(NULL, (const void **)a, 2, &kCFTypeArrayCallBacks);
        tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceDublinCore, kCGImageMetadataPrefixDublinCore, S("subject"), kCGImageMetadataTypeArrayOrdered, av);
        emit("F92 settag subject=%d", tg ? (int)CGImageMetadataSetTagWithPath(md, NULL, S("dc:subject"), tg) : -1);
        if (tg) CFRelease(tg);
        if (av) CFRelease(av);
    }
    tg = CGImageMetadataTagCreate(S("http://example.com/foo/"), S("foo"), S("Num"), kCGImageMetadataTypeString, S("42"));
    emit("F92 settag unregfoo=%d", tg ? (int)CGImageMetadataSetTagWithPath(md, NULL, S("foo:Num"), tg) : -1);
    if (tg) CFRelease(tg);
    dumpsorted("settag", md);
    CFRelease(md);
    /* mismatch + indexed settag on a fresh container */
    CGMutableImageMetadataRef md2 = CGImageMetadataCreateMutable();
    tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceTIFF, kCGImageMetadataPrefixTIFF, S("Orientation"), kCGImageMetadataTypeString, S("9"));
    emit("F92 settag mismatch=%d", tg ? (int)CGImageMetadataSetTagWithPath(md2, NULL, S("exif:Flash"), tg) : -1);
    if (tg) CFRelease(tg);
    tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceDublinCore, kCGImageMetadataPrefixDublinCore, S("subject"), kCGImageMetadataTypeString, S("elem"));
    emit("F92 settag idx=%d", tg ? (int)CGImageMetadataSetTagWithPath(md2, NULL, S("dc:subject[0]"), tg) : -1);
    if (tg) CFRelease(tg);
    qtag("settagmm", md2, NULL, "exif:Flash");
    dumpsorted("settagmm", md2);
    dumpXmpLen("settagmm", md2);
    CFRelease(md2);
}
static void c_remove(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("rem", md, "exif:Flash", "a");
    setvs("rem", md, "dc:subject[0]", "s0");
    setvs("rem", md, "dc:subject[1]", "s1");
    emit("F92 rem flash=%d", (int)CGImageMetadataRemoveTagWithPath(md, NULL, S("exif:Flash")));
    emit("F92 rem flash2=%d", (int)CGImageMetadataRemoveTagWithPath(md, NULL, S("exif:Flash")));
    emit("F92 rem subject=%d", (int)CGImageMetadataRemoveTagWithPath(md, NULL, S("dc:subject")));
    emit("F92 rem missing=%d", (int)CGImageMetadataRemoveTagWithPath(md, NULL, S("exif:Nope")));
    setvs("rem", md, "exif:Mode", "scalar");
    emit("F92 rem scalarfield=%d", (int)CGImageMetadataRemoveTagWithPath(md, NULL, S("exif:Mode.Fired")));
    emit("F92 rem unreg=%d", (int)CGImageMetadataRemoveTagWithPath(md, NULL, S("zz:Thing")));
    dumpsorted("rem", md);
    CFRelease(md);
}
static void c_matching(void)
{
    const char *tiff[] = {"Orientation","Make","Model","Software","Artist","Copyright","DateTime","ImageDescription","XResolution","YResolution","ResolutionUnit","HostComputer","DocumentName","Compression","PhotometricInterpretation","BogusProp"};
    const char *exif[] = {"DateTimeOriginal","DateTimeDigitized","ExposureTime","FNumber","FocalLength","ISOSpeedRatings","ExifVersion","PixelXDimension","PixelYDimension","ColorSpace","Flash","MeteringMode","ExposureProgram","LensModel","LensMake","UserComment","RelatedSoundFile"};
    const char *iptc[] = {"Caption","Keywords","Credit","Source","Headline","ObjectName","Byline","CopyrightNotice","DateCreated","TimeCreated","City","StateProvince","CountryPrimaryLocation","Urgency","Category","SupplementalCategories","TransmissionReference","WriterEditor","Instructions","SpecialInstructions","ProvinceState"};
    const char *gps[] = {"Latitude","Longitude","Altitude","TimeStamp","DateStamp","Speed","ImgDirection","DestDistance","ProcessingMethod","AreaInformation","Version"};
    struct { const char *d; const char **ps; int n; } groups[] = {{"{TIFF}",tiff,16},{"{Exif}",exif,17},{"{IPTC}",iptc,21},{"{GPS}",gps,11}};
    for (int g = 0; g < 4; g++) {
        for (int i = 0; i < groups[g].n; i++) {
            CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
            bool ok = CGImageMetadataSetValueMatchingImageProperty(md, S(groups[g].d), S(groups[g].ps[i]), S("V"));
            CGImageMetadataTagRef t = ok ? CGImageMetadataCopyTagMatchingImageProperty(md, S(groups[g].d), S(groups[g].ps[i])) : NULL;
            if (t) {
                char o[4096]; flattag(t, o, sizeof o);
                emit("F92 match %s/%s=1 %s", groups[g].d, groups[g].ps[i], o);
                CFRelease(t);
            } else {
                emit("F92 match %s/%s=%d NULL", groups[g].d, groups[g].ps[i], (int)ok);
            }
            CFRelease(md);
        }
    }
    /* reverse lookups + overwrite semantics */
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("match", md, "photoshop:DateCreated", "2001-01-01T00:00:00");
    setvs("match", md, "xmp:CreatorTool", "Soft");
    setvs("match", md, "dc:subject", "kw");
    setvs("match", md, "exif:GPSLatitude", "1.5");
    struct { const char *d; const char *p; } rev[] = {{"{Exif}","DateTimeOriginal"},{"{TIFF}","Software"},{"{IPTC}","Keywords"},{"{GPS}","Latitude"},{"{IPTC}","Caption"},{"{TIFF}","Orientation"}};
    for (int i = 0; i < 6; i++) {
        CGImageMetadataTagRef t = CGImageMetadataCopyTagMatchingImageProperty(md, S(rev[i].d), S(rev[i].p));
        if (t) { char o[4096]; flattag(t, o, sizeof o); emit("F92 matchrev %s/%s %s", rev[i].d, rev[i].p, o); CFRelease(t); }
        else emit("F92 matchrev %s/%s NULL", rev[i].d, rev[i].p);
    }
    setvs("match", md, "tiff:Orientation", "1");
    emit("F92 matchov setmatch=%d", (int)CGImageMetadataSetValueMatchingImageProperty(md, S("{TIFF}"), S("Orientation"), S("6")));
    qstr("matchov", md, NULL, "tiff:Orientation");
    CFRelease(md);
    /* setmatch onto an existing array tag, and with an array value */
    CGMutableImageMetadataRef md2 = CGImageMetadataCreateMutable();
    setvs("matchq", md2, "dc:subject[0]", "a");
    emit("F92 matchq setmatch=%d", (int)CGImageMetadataSetValueMatchingImageProperty(md2, S("{IPTC}"), S("Keywords"), S("kw2")));
    /* CopyTagMatchingImageProperty crashes the host on this NULL-valued tag; dump via CopyTags */
    dumpsorted("matchq", md2);
    CFRelease(md2);
    CGMutableImageMetadataRef md3 = CGImageMetadataCreateMutable();
    {
        CFStringRef a[2] = {S("k1"), S("k2")};
        CFArrayRef av = CFArrayCreate(NULL, (const void **)a, 2, &kCFTypeArrayCallBacks);
        emit("F92 matcharr setmatch=%d", (int)CGImageMetadataSetValueMatchingImageProperty(md3, S("{IPTC}"), S("Keywords"), av));
        if (av) CFRelease(av);
    }
    dumpsorted("matcharr", md3);
    emit("F92 matchbare=%d", (int)CGImageMetadataSetValueMatchingImageProperty(md3, S("TIFF"), S("Orientation"), S("3")));
    CFRelease(md3);
}
static void c_xmpser(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("xmp", md, "exif:Flash", "yes");
    setvs("xmp", md, "dc:subject[0]", "alpha");
    setvs("xmp", md, "dc:subject[1]", "beta");
    setvs("xmp", md, "exif:Mode.Fired", "y");
    setvs("xmp", md, "dc:description[x-default]", "english");
    setvs("xmp", md, "dc:description[en]", "hello en");
    setvs("xmp", md, "dc:description[de]", "hallo");
    setvs("xmp", md, "xmp:Label", "a<b>&\"q\"'apos");
    setvs("xmp", md, "tiff:Make", "line1\nline2\ttab");
    setvs("xmp", md, "exif:Empty", "");
    setvs("xmp", md, "xmp:City", "caf\xc3\xa9 \xe2\x82\xac");
    dumpsorted("xmp", md);
    CFDataRef x1 = CGImageMetadataCreateXMPData(md, NULL);
    CFDataRef x2 = CGImageMetadataCreateXMPData(md, NULL);
    emit("F92 xmp nonnull=%d len=%ld det=%d", (int)(x1 != NULL), x1 ? (long)CFDataGetLength(x1) : -1L, (int)(x1 && x2 && CFEqual(x1, x2)));
    {
        CFMutableDictionaryRef opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(opts, S("bogus"), S("opt"));
        CFDataRef xo = CGImageMetadataCreateXMPData(md, opts);
        emit("F92 xmp bogopts-len-equal=%d", (int)(xo && x1 && CFDataGetLength(xo) == CFDataGetLength(x1)));
        if (xo) CFRelease(xo);
        CFRelease(opts);
    }
    CGImageMetadataRef rm = x1 ? CGImageMetadataCreateFromXMPData(x1) : NULL;
    emit("F92 xmpre nonnull=%d", (int)(rm != NULL));
    qstr("xmpre", rm, NULL, "exif:Flash");
    qtag("xmpre", rm, NULL, "dc:subject[1]");
    qstr("xmpre", rm, NULL, "exif:Mode.Fired");
    qstr("xmpre", rm, NULL, "tiff:Make");
    qstr("xmpre", rm, NULL, "xmp:Label");
    qstr("xmpre", rm, NULL, "xmp:City");
    qstr("xmpre", rm, NULL, "dc:description");
    if (rm) { CFArrayRef ts = CGImageMetadataCopyTags(rm); emit("F92 xmpre ntags=%ld", ts ? (long)CFArrayGetCount(ts) : -1L); if (ts) CFRelease(ts); CFRelease(rm); }
    if (x1) CFRelease(x1);
    if (x2) CFRelease(x2);
    CFRelease(md);
    CGMutableImageMetadataRef empty = CGImageMetadataCreateMutable();
    emit("F92 xmpempty null=%d", (int)(CGImageMetadataCreateXMPData(empty, NULL) == NULL));
    CFRelease(empty);
    CGMutableImageMetadataRef iio = CGImageMetadataCreateMutable();
    setvs("xmpiio", iio, "iio:hasXMP", "True");
    dumpXmpLen("xmpiio", iio);
    CFRelease(iio);
}
static void c_fromxmp(void)
{
    CGImageMetadataRef m;
    m = fromxmp("fxattr", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\" exif:Flash=\"a&lt;b&gt;&amp;&quot;q&quot;\"><exif:Mode>x&lt;y&gt;&amp;z</exif:Mode></rdf:Description></rdf:RDF></x:xmpmeta>");
    dumpsorted("fxattr", m); if (m) CFRelease(m);
    m = fromxmp("fxseq", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:subject><rdf:Seq><rdf:li>one</rdf:li><rdf:li>two</rdf:li></rdf:Seq></dc:subject></rdf:Description></rdf:RDF></x:xmpmeta>");
    dumpsorted("fxseq", m); if (m) CFRelease(m);
    m = fromxmp("fxbag", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:subject><rdf:Bag><rdf:li>one</rdf:li></rdf:Bag></dc:subject></rdf:Description></rdf:RDF></x:xmpmeta>");
    dumpsorted("fxbag", m); if (m) CFRelease(m);
    m = fromxmp("fxalt", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title><rdf:Alt><rdf:li xml:lang=\"en\">ENVAL</rdf:li><rdf:li xml:lang=\"de\">DEVAL</rdf:li></rdf:Alt></dc:title></rdf:Description></rdf:RDF></x:xmpmeta>");
    dumpsorted("fxalt", m);
    qtag("fxalt", m, NULL, "dc:title[en]");
    qtag("fxalt", m, NULL, "dc:title[0]");
    qstr("fxalt", m, NULL, "dc:title");
    if (m) CFRelease(m);
    /* x-default present: only existence/strval checks (host alt-parse value quirk excluded) */
    m = fromxmp("fxaltdef", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title><rdf:Alt><rdf:li xml:lang=\"en\">ENVAL</rdf:li><rdf:li xml:lang=\"x-default\">DEFVAL</rdf:li></rdf:Alt></dc:title></rdf:Description></rdf:RDF></x:xmpmeta>");
    qstr("fxaltdef", m, NULL, "dc:title");
    emit("F92 fxaltdef hasen=%d", (int)(CGImageMetadataCopyTagWithPath(m, NULL, S("dc:title[en]")) != NULL));
    if (m) CFRelease(m);
    m = fromxmp("fxstruct", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\"><exif:Flash rdf:parseType=\"Resource\"><exif:Fired>yes</exif:Fired></exif:Flash></rdf:Description></rdf:RDF></x:xmpmeta>");
    dumpsorted("fxstruct", m); if (m) CFRelease(m);
    m = fromxmp("fxstruct2", "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\"><exif:Flash><rdf:Description><exif:Fired>yes</exif:Fired></rdf:Description></exif:Flash></rdf:Description></rdf:RDF></x:xmpmeta>");
    dumpsorted("fxstruct2", m); if (m) CFRelease(m);
    const char *junk[] = {"", "not xml at all", "<x:xmpmeta/>",
        "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\" exif:Flash=\"yes\"/></rdf:RDF>",
        "\n<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\" exif:Flash=\"yes\"/></rdf:RDF></x:xmpmeta>",
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\"></rdf:Description></rdf:RDF></x:xmpmeta>",
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"><rdf:Description rdf:about=\"\"><zz:Thing>val</zz:Thing></rdf:Description></rdf:RDF></x:xmpmeta>"};
    for (unsigned i = 0; i < sizeof(junk) / sizeof(junk[0]); i++) {
        char lab[32]; snprintf(lab, sizeof lab, "fxjunk%u", i);
        CGImageMetadataRef jm = fromxmp(lab, junk[i]);
        if (jm) CFRelease(jm);
    }
}
static void c_parentops(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("par", md, "dc:subject[0]", "a");
    CGImageMetadataTagRef par = CGImageMetadataCopyTagWithPath(md, NULL, S("dc:subject"));
    emit("F92 par setv1=%d", par ? (int)CGImageMetadataSetValueWithPath(md, par, S("[1]"), S("b")) : -1);
    qstr("paruncommitted", md, NULL, "dc:subject[1]");
    qstr("parparent", md, par, "[1]");
    emit("F92 par commit=%d", par ? (int)CGImageMetadataSetTagWithPath(md, NULL, S("dc:subject"), par) : -1);
    if (par) CFRelease(par);
    qstr("parcommitted", md, NULL, "dc:subject[1]");
    /* struct parent new field, uncommitted then committed */
    setvs("par", md, "exif:Flash.Fired", "yes");
    CGImageMetadataTagRef par2 = CGImageMetadataCopyTagWithPath(md, NULL, S("exif:Flash"));
    emit("F92 par2 setv=%d", par2 ? (int)CGImageMetadataSetValueWithPath(md, par2, S("Mode"), S("auto")) : -1);
    qstr("par2uncommitted", md, NULL, "exif:Flash.Mode");
    emit("F92 par2 commit=%d", par2 ? (int)CGImageMetadataSetTagWithPath(md, NULL, S("exif:Flash"), par2) : -1);
    if (par2) CFRelease(par2);
    qstr("par2committed", md, NULL, "exif:Flash.Mode");
    /* tag from CopyTags is a live reference */
    CFArrayRef ts = CGImageMetadataCopyTags(md);
    CGImageMetadataTagRef live = NULL;
    if (ts) for (CFIndex i = 0; i < CFArrayGetCount(ts); i++) {
        CGImageMetadataTagRef t = (CGImageMetadataTagRef)CFArrayGetValueAtIndex(ts, i);
        char nm[128]; pcs(CGImageMetadataTagCopyName(t), nm, sizeof nm);
        if (!strcmp(nm, "Flash")) live = t;
    }
    emit("F92 parlive setv=%d", live ? (int)CGImageMetadataSetValueWithPath(md, live, S("Mode2"), S("x")) : -1);
    if (ts) CFRelease(ts);
    qstr("parlive", md, NULL, "exif:Flash.Mode2");
    CFRelease(md);
}
static void c_transitions(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("trans", md, "exif:Flash", "scalar");
    setvs("trans", md, "exif:Flash[0]", "elem0");
    setvs("trans", md, "exif:Flash.Fired", "yes");
    qstr("trans", md, NULL, "exif:Flash");
    setvs("trans", md, "dc:subject[0]", "s0");
    setvs("trans", md, "dc:subject[abc]", "altabc");
    setvs("trans", md, "dc:subject[x-default]", "def");
    setvs("trans", md, "dc:description[en]", "english");
    setvs("trans", md, "dc:description[0]", "idx");
    setvs("trans", md, "dc:description.Fired", "x");
    qstr("trans", md, NULL, "dc:description[en]");
    /* scalar value onto an array tag: value replaced, type kept */
    setvs("trans", md, "dc:subject", "scalar-now");
    qtag("trans", md, NULL, "dc:subject");
    qstr("trans", md, NULL, "dc:subject");
    qtag("trans", md, NULL, "dc:subject[0]");
    /* scalar value onto a struct tag: type kept, fields gone */
    setvs("trans", md, "exif:Mode.Fired", "y");
    setvs("trans", md, "exif:Mode", "scalar");
    qtag("trans", md, NULL, "exif:Mode");
    qtag("trans", md, NULL, "exif:Mode.Fired");
    /* alt overwrite same language */
    setvs("trans", md, "dc:description[en]", "one");
    setvs("trans", md, "dc:description[en]", "two");
    qtag("trans", md, NULL, "dc:description");
    dumpsorted("trans", md);
    CFRelease(md);
}
static void c_values(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CFNumberRef n1 = CFNumberCreate(NULL, kCFNumberIntType, &(int){7});
    CFNumberRef n2 = CFNumberCreate(NULL, kCFNumberIntType, &(int){8});
    CFTypeRef aa[2] = {(CFTypeRef)n1, (CFTypeRef)n2};
    CFArrayRef av = CFArrayCreate(NULL, aa, 2, &kCFTypeArrayCallBacks);
    emit("F92 val numarray=%d", (int)CGImageMetadataSetValueWithPath(md, NULL, S("dc:subject"), av));
    {
        CGImageMetadataTagRef t = CGImageMetadataCopyTagWithPath(md, NULL, S("dc:subject"));
        CFTypeRef v = t ? CGImageMetadataTagCopyValue(t) : NULL;
        CFTypeRef e0 = (v && CFGetTypeID(v) == CFArrayGetTypeID()) ? CFArrayGetValueAtIndex((CFArrayRef)v, 0) : NULL;
        const char *kind = "none";
        if (e0) {
            CFTypeID eid = CFGetTypeID(e0);
            kind = eid == CFNumberGetTypeID() ? "num" : eid == CFStringGetTypeID() ? "str" : eid == CGImageMetadataTagGetTypeID() ? "tag" : "other";
        }
        emit("F92 val numarray type=%ld elem0=%s", t ? (long)CGImageMetadataTagGetType(t) : -9L, kind);
        if (v) CFRelease(v);
        if (t) CFRelease(t);
    }
    qtag("val", md, NULL, "dc:subject[0]");
    qstr("val", md, NULL, "dc:subject");
    if (av) CFRelease(av);
    if (n1) CFRelease(n1);
    if (n2) CFRelease(n2);
    CFRelease(md);
    CGMutableImageMetadataRef md2 = CGImageMetadataCreateMutable();
    CGImageMetadataTagRef et = CGImageMetadataTagCreate(kCGImageMetadataNamespaceDublinCore, kCGImageMetadataPrefixDublinCore, S("subject"), kCGImageMetadataTypeString, S("tagval"));
    CFTypeRef ta[1] = {(CFTypeRef)et};
    CFArrayRef tav = CFArrayCreate(NULL, ta, 1, &kCFTypeArrayCallBacks);
    emit("F92 val tagarray=%d", (int)CGImageMetadataSetValueWithPath(md2, NULL, S("dc:subject"), tav));
    qstr("val", md2, NULL, "dc:subject[0]");
    if (tav) CFRelease(tav);
    if (et) CFRelease(et);
    CFRelease(md2);
    /* NULL and data values are no-ops returning true */
    CGMutableImageMetadataRef md3 = CGImageMetadataCreateMutable();
    emit("F92 val null=%d", (int)CGImageMetadataSetValueWithPath(md3, NULL, S("exif:Flash"), NULL));
    CFDataRef dd = CFDataCreate(NULL, (const UInt8 *)"abc", 3);
    emit("F92 val data=%d", (int)CGImageMetadataSetValueWithPath(md3, NULL, S("exif:Flash"), dd));
    if (dd) CFRelease(dd);
    dumpsorted("valnoop", md3);
    CFRelease(md3);
}
static void c_nil(void)
{
    emit("F92 nil copytag-mdnull=%d", (int)(CGImageMetadataCopyTagWithPath(NULL, NULL, S("exif:Flash")) == NULL));
    emit("F92 nil strval-mdnull=%d", (int)(CGImageMetadataCopyStringValueWithPath(NULL, NULL, S("exif:Flash")) == NULL));
    emit("F92 nil setv-mdnull=%d", (int)CGImageMetadataSetValueWithPath(NULL, NULL, S("exif:Flash"), S("v")));
    emit("F92 nil remove-mdnull=%d", (int)CGImageMetadataRemoveTagWithPath(NULL, NULL, S("exif:Flash")));
    emit("F92 nil setmatch-mdnull=%d", (int)CGImageMetadataSetValueMatchingImageProperty(NULL, S("{TIFF}"), S("Orientation"), S("3")));
    {
        CFErrorRef e = NULL;
        bool ok = CGImageMetadataRegisterNamespaceForPrefix(NULL, S("http://e.com/"), S("e"), &e);
        char dom[256]; dom[0] = 0; long code = -99;
        if (e) { pcs(CFErrorGetDomain(e), dom, sizeof dom); code = (long)CFErrorGetCode(e); CFRelease(e); }
        emit("F92 nil reg-mdnull=%d dom=%s code=%ld", (int)ok, dom, code);
    }
    emit("F92 nil fromxmp=%d", (int)(CGImageMetadataCreateFromXMPData(NULL) == NULL));
    emit("F92 nil createxmp=%d", (int)(CGImageMetadataCreateXMPData(NULL, NULL) == NULL));
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    emit("F92 nil copytag-pathnull=%d", (int)(CGImageMetadataCopyTagWithPath(md, NULL, NULL) == NULL));
    emit("F92 nil setv-pathnull=%d", (int)CGImageMetadataSetValueWithPath(md, NULL, NULL, S("v")));
    {
        CGImageMetadataTagRef tg = CGImageMetadataTagCreate(kCGImageMetadataNamespaceExif, kCGImageMetadataPrefixExif, S("Flash"), 1, S("x"));
        emit("F92 nil settag-mdnull=%d", (int)CGImageMetadataSetTagWithPath(NULL, NULL, S("exif:Flash"), tg));
        emit("F92 nil settag-tagnull=%d", (int)CGImageMetadataSetTagWithPath(md, NULL, S("exif:Flash"), NULL));
        emit("F92 nil settag-pathnull=%d", (int)CGImageMetadataSetTagWithPath(md, NULL, NULL, tg));
        if (tg) CFRelease(tg);
    }
    emit("F92 nil match-dictnull=%d", (int)(CGImageMetadataCopyTagMatchingImageProperty(md, NULL, S("Orientation")) == NULL));
    emit("F92 nil match-propnull=%d", (int)(CGImageMetadataCopyTagMatchingImageProperty(md, S("{TIFF}"), NULL) == NULL));
    CFRelease(md);
}
static void c_enum(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("enum", md, "exif:Flash.Fired", "yes");
    setvs("enum", md, "dc:subject[0]", "a");
    setvs("enum", md, "dc:subject[1]", "b");
    NSMutableArray *paths = [NSMutableArray array];
    CGImageMetadataEnumerateTagsUsingBlock(md, NULL, NULL, ^bool(CFStringRef path, CGImageMetadataTagRef tag) {
        (void)tag; char b[512]; pcs(path, b, sizeof b); [paths addObject:[NSString stringWithUTF8String:b]]; return true;
    });
    {
        char **lines = calloc([paths count] ? [paths count] : 1, sizeof(char *));
        for (NSUInteger i = 0; i < [paths count]; i++) lines[i] = strdup([[paths objectAtIndex:i] UTF8String]);
        qsort(lines, [paths count], sizeof(char *), cmpstr);
        for (NSUInteger i = 0; i < [paths count]; i++) { emit("F92 enum top %s", lines[i]); free(lines[i]); }
        free(lines);
    }
    [paths removeAllObjects];
    CFMutableDictionaryRef opts = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(opts, kCGImageMetadataEnumerateRecursively, kCFBooleanTrue);
    CGImageMetadataEnumerateTagsUsingBlock(md, NULL, opts, ^bool(CFStringRef path, CGImageMetadataTagRef tag) {
        (void)tag; char b[512]; pcs(path, b, sizeof b); [paths addObject:[NSString stringWithUTF8String:b]]; return true;
    });
    {
        char **lines = calloc([paths count] ? [paths count] : 1, sizeof(char *));
        for (NSUInteger i = 0; i < [paths count]; i++) lines[i] = strdup([[paths objectAtIndex:i] UTF8String]);
        qsort(lines, [paths count], sizeof(char *), cmpstr);
        for (NSUInteger i = 0; i < [paths count]; i++) { emit("F92 enum rec %s", lines[i]); free(lines[i]); }
        free(lines);
    }
    [paths removeAllObjects];
    CGImageMetadataEnumerateTagsUsingBlock(md, S("exif:Flash"), NULL, ^bool(CFStringRef path, CGImageMetadataTagRef tag) {
        (void)tag; char b[512]; pcs(path, b, sizeof b); [paths addObject:[NSString stringWithUTF8String:b]]; return true;
    });
    {
        char **lines = calloc([paths count] ? [paths count] : 1, sizeof(char *));
        for (NSUInteger i = 0; i < [paths count]; i++) lines[i] = strdup([[paths objectAtIndex:i] UTF8String]);
        qsort(lines, [paths count], sizeof(char *), cmpstr);
        for (NSUInteger i = 0; i < [paths count]; i++) { emit("F92 enum root %s", lines[i]); free(lines[i]); }
        free(lines);
    }
    {
        __block int seen = 0;
        CGImageMetadataEnumerateTagsUsingBlock(md, NULL, NULL, ^bool(CFStringRef path, CGImageMetadataTagRef tag) {
            (void)path; (void)tag; seen++; return false;
        });
        emit("F92 enum stop seen=%d", seen);
    }
    if (opts) CFRelease(opts);
    CFRelease(md);
}
static void c_mutcopy(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    setvs("mc", md, "exif:Flash", "orig");
    setvs("mc", md, "dc:subject[0]", "orig0");
    CGMutableImageMetadataRef cp = CGImageMetadataCreateMutableCopy(md);
    setvs("mc", cp, "exif:Flash", "changed");
    CGImageMetadataTagRef par = CGImageMetadataCopyTagWithPath(cp, NULL, S("dc:subject"));
    emit("F92 mc parset=%d", par ? (int)CGImageMetadataSetValueWithPath(cp, par, S("[0]"), S("changed0")) : -1);
    emit("F92 mc commit=%d", par ? (int)CGImageMetadataSetTagWithPath(cp, NULL, S("dc:subject"), par) : -1);
    if (par) CFRelease(par);
    qstr("mcorig", md, NULL, "exif:Flash");
    qstr("mcorig", md, NULL, "dc:subject[0]");
    qstr("mccopy", cp, NULL, "exif:Flash");
    qstr("mccopy", cp, NULL, "dc:subject[0]");
    emit("F92 mc regcopy=%d", (int)CGImageMetadataRegisterNamespaceForPrefix(cp, S("http://example.com/z/"), S("zfoo"), NULL));
    setvs("mccopy", cp, "zfoo:Thing", "v");
    setvs("mcorig", md, "zfoo:Thing", "v");
    if (cp) CFRelease(cp);
    CFRelease(md);
}
static void c_qualifier(void)
{
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/foo/"), S("foo"), NULL);
    CGImageMetadataRegisterNamespaceForPrefix(md, S("http://example.com/bar/"), S("bar"), NULL);
    setvs("qual", md, "foo:product", "widget");
    emit("F92 qual set=%d", (int)CGImageMetadataSetValueWithPath(md, NULL, S("foo:product?bar:manufacturer"), S("ACME")));
    qtag("qual", md, NULL, "foo:product");
    qtag("qual", md, NULL, "foo:product?bar:manufacturer");
    qstr("qual", md, NULL, "foo:product?bar:manufacturer");
    dumpXmpLen("qual", md);
    CFRelease(md);
    CGMutableImageMetadataRef md2 = CGImageMetadataCreateMutable();
    CGImageMetadataRegisterNamespaceForPrefix(md2, S("http://example.com/foo/"), S("foo"), NULL);
    emit("F92 qualonly set=%d", (int)CGImageMetadataSetValueWithPath(md2, NULL, S("foo:product?bar:manufacturer"), S("ACME")));
    qtag("qualonly", md2, NULL, "foo:product");
    dumpsorted("qualonly", md2);
    CFRelease(md2);
}
static void c_pathgrammar(void)
{
    const char *paths[] = {"", ":", ":Flash", "exif:", "exif", "exif:Flash.", "exif:.Flash", "exif:Flash[]", "exif:Flash[-1]", "exif:Flash[abc]", "exif:Flash[1a]", "exif:Flash[0", "exif:Flash]", "EXIF:Flash", "tiff:Orientation ", " exif:Flash", "dc.description[de]"};
    CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        emit("F92 path set[%s]=%d", paths[i], (int)CGImageMetadataSetValueWithPath(md, NULL, S(paths[i]), S("v")));
    }
    dumpsorted("path", md);
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        emit("F92 path copy[%s] null=%d", paths[i], (int)(CGImageMetadataCopyTagWithPath(md, NULL, S(paths[i])) == NULL));
    }
    CFRelease(md);
}
static void c_builtins(void)
{
    const char *paths[] = {"pdf:Producer", "xmpMM:DocumentID", "xmpRights:Marked", "aux:LensInfo", "Iptc4xmpCore:CreatorContactInfo", "Iptc4xmpExt:PersonInImage", "exifEX:PhotographicSensitivity", "stEvt:action", "xml:lang", "iio:hasXMP", "xmp:Label", "dc:title"};
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        CGMutableImageMetadataRef md = CGImageMetadataCreateMutable();
        emit("F92 builtin [%s]=%d", paths[i], (int)CGImageMetadataSetValueWithPath(md, NULL, S(paths[i]), S("v")));
        CFRelease(md);
    }
}

int main(void)
{
    emit("F92 START");
    RUN_CASE("basic", c_basic);
    RUN_CASE("arrays", c_arrays);
    RUN_CASE("alt", c_alt);
    RUN_CASE("struct", c_struct);
    RUN_CASE("register", c_register);
    RUN_CASE("tagcreate", c_tagcreate);
    RUN_CASE("settag", c_settag);
    RUN_CASE("remove", c_remove);
    RUN_CASE("matching", c_matching);
    RUN_CASE("xmpser", c_xmpser);
    RUN_CASE("fromxmp", c_fromxmp);
    RUN_CASE("parentops", c_parentops);
    RUN_CASE("transitions", c_transitions);
    RUN_CASE("values", c_values);
    RUN_CASE("nil", c_nil);
    RUN_CASE("enum", c_enum);
    RUN_CASE("mutcopy", c_mutcopy);
    RUN_CASE("qualifier", c_qualifier);
    RUN_CASE("pathgrammar", c_pathgrammar);
    RUN_CASE("builtins", c_builtins);
    emit("F92 DONE");
    return 0;
}
