#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void *open_img(const char *name, const char *path) {
    void *h = dlopen(path, RTLD_LAZY | RTLD_LOCAL);
    printf("IMAGE %s %s\n", name, h ? "OPEN" : "FAIL");
    if (!h) printf("IMAGE %s ERR %s\n", name, dlerror());
    return h;
}
static void sym(void *h, const char *lib, const char *name) {
    if (!h) { printf("SYM %s %s MISSING\n", lib, name); return; }
    dlerror();
    void *p = dlsym(h, name);
    printf("SYM %s %s %s\n", lib, name, p ? "EXISTS" : "MISSING");
}
static void version_vars(void *h, const char *lib, const char *vname, const char *sname) {
    if (!h) { printf("VER %s MISSING\n", lib); printf("STR %s MISSING\n", lib); return; }
    double *v = (double *)dlsym(h, vname);
    if (v) printf("VER %s %.17g\n", lib, *v);
    else printf("VER %s MISSING\n", lib);
    char *s = (char *)dlsym(h, sname);
    if (s) {
        char buf[256]; size_t i = 0;
        for (const char *p = s; *p && i < sizeof(buf) - 3; p++) {
            if (*p == '\n') { buf[i++]='\\'; buf[i++]='n'; } else buf[i++] = *p;
        }
        buf[i] = 0;
        printf("STR %s %s\n", lib, buf);
    } else printf("STR %s MISSING\n", lib);
}

int main(void) {
    const char *as = "/System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices";
    const char *co = "/System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa";
    void *h_as = open_img("ApplicationServices", as);
    void *h_co = open_img("Cocoa", co);
    version_vars(h_as, "ApplicationServices", "ApplicationServicesVersionNumber", "ApplicationServicesVersionString");
    version_vars(h_co, "Cocoa", "CocoaVersionNumber", "CocoaVersionString");

    sym(h_as, "CoreGraphics", "CGColorSpaceCreateDeviceRGB");
    sym(h_as, "CoreText", "CTFontCreateWithName");
    sym(h_as, "ImageIO", "CGImageSourceCreateWithURL");
    sym(h_as, "CoreServices", "CFBundleGetMainBundle");
    sym(h_as, "OpenGL", "CGLBindBuffer");
    sym(h_as, "ColorSync", "ColorSyncAPIVersion");
    sym(h_as, "HIServices", "AXAPIEnabled");
    sym(h_as, "HIServices", "AXIsProcessTrusted");
    sym(h_as, "ATS", "ATSFontFindFromName");
    sym(h_as, "PrintCore", "PMPrinterCreateFromPrinter");
    sym(h_as, "QD", "NewRgn");
    sym(h_as, "ColorSyncLegacy", "CMOpenProfile");
    sym(h_as, "SpeechSynthesis", "SpeakText");
    sym(h_as, "SpeechSynthesis", "SpeechManagerVersion");

    sym(h_co, "AppKit", "OBJC_CLASS_$_NSApplication");
    sym(h_co, "Foundation", "OBJC_CLASS_$_NSString");
    sym(h_co, "CoreData", "OBJC_CLASS_$_NSManagedObjectContext");

    uint32_t (*csver)(void) = (uint32_t (*)(void))dlsym(h_as, "ColorSyncAPIVersion");
    printf("CALL ColorSyncAPIVersion %s\n", csver ? "yes" : "MISSING");
    if (csver) printf("VAL ColorSyncAPIVersion 0x%08x\n", csver());
    unsigned char (*axapi)(void) = (unsigned char (*)(void))dlsym(h_as, "AXAPIEnabled");
    if (axapi) printf("VAL AXAPIEnabled %d\n", axapi());
    unsigned char (*axtrust)(void) = (unsigned char (*)(void))dlsym(h_as, "AXIsProcessTrusted");
    if (axtrust) printf("VAL AXIsProcessTrusted %d\n", axtrust());
    unsigned char (*axtrust2)(const void *) = (unsigned char (*)(const void *))dlsym(h_as, "AXIsProcessTrustedWithOptions");
    if (axtrust2) printf("VAL AXIsProcessTrustedWithOptionsNULL %d\n", axtrust2(NULL));

    const char *nested = "/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks";
    char path[512];
    const char *subs[] = {"ATS", "ATSUI", "ColorSyncLegacy", "HIServices", "PrintCore", "QD", "SpeechSynthesis"};
    for (unsigned i = 0; i < sizeof(subs)/sizeof(subs[0]); i++) {
        snprintf(path, sizeof path, "%s/%s.framework/Versions/A/%s", nested, subs[i], subs[i]);
        void *h = open_img(subs[i], path);
        if (h) dlclose(h);
    }
    void *h_cs = open_img("ColorSync", "/System/Library/Frameworks/ColorSync.framework/Versions/A/ColorSync");
    sym(h_cs, "ColorSync", "ColorSyncAPIVersion");
    printf("PROBE DONE\n");
    return 0;
}
