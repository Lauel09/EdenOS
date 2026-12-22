// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFError.h>
#include <CoreFoundation/CFDictionary.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <mach/machine.h>

static CFURLRef furl(const char *path) { return CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, strlen(path), false); }
static void wfile(const char *path, const char *data) { FILE *f = fopen(path, "w"); if (f) { fputs(data, f); fclose(f); } }
static void urlPrint(const char *tag, CFURLRef u) {
    if (!u) { printf("%s url=nil\n", tag); return; }
    CFStringRef s = CFURLCopyPath(u);
    char b[1024] = "";
    if (s) { CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8); CFRelease(s); }
    printf("%s url=%s\n", tag, b);
}
static void strPrint(const char *tag, CFStringRef s) {
    char b[256] = "";
    if (s) CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
    printf("%s=%s\n", tag, s ? b : "nil");
    if (s) CFRelease(s);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *root = "/tmp/F32probe";
    char cmd[1024];
    snprintf(cmd, sizeof cmd, "rm -rf %s/Test.bundle %s/NoExec.bundle %s/TextExec.bundle; mkdir -p %s/Test.bundle/Contents/Resources/en.lproj %s/Test.bundle/Contents/Resources/fr.lproj %s/Test.bundle/Contents/MacOS %s/NoExec.bundle/Contents/Resources %s/TextExec.bundle/Contents/MacOS %s/TextExec.bundle/Contents/Resources",
             root, root, root, root, root, root, root, root, root);
    system(cmd);
    char bp[600];
    snprintf(bp, sizeof bp, "%s/Test.bundle/Contents/Info.plist", root);
    wfile(bp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>TestExec</string><key>CFBundleIdentifier</key><string>com.example.test</string><key>CFBundleDevelopmentRegion</key><string>en</string></dict></plist>\n");
    char br[600];
    snprintf(br, sizeof br, "%s/Test.bundle/Contents/Resources/data.txt", root); wfile(br, "data\n");
    snprintf(br, sizeof br, "%s/Test.bundle/Contents/Resources/en.lproj/data.txt", root); wfile(br, "data-en\n");
    snprintf(br, sizeof br, "%s/Test.bundle/Contents/Resources/img.png", root); wfile(br, "png\n");
    snprintf(br, sizeof br, "%s/Test.bundle/Contents/Resources/en.lproj/Localizable.strings", root);
    wfile(br, "\"hello\" = \"Hello-en\";\n\"bye\" = \"Bye-en\";\n");
    char be[600];
    snprintf(be, sizeof be, "%s/Test.bundle/Contents/MacOS/TestExec", root);
    snprintf(cmd, sizeof cmd, "cp /bin/true %s 2>/dev/null || cp /usr/bin/true %s 2>/dev/null; chmod +x %s 2>/dev/null; true", be, be, be);
    system(cmd);
    snprintf(bp, sizeof bp, "%s/NoExec.bundle/Contents/Info.plist", root);
    wfile(bp, "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>GhostExec</string></dict></plist>");
    snprintf(bp, sizeof bp, "%s/TextExec.bundle/Contents/Info.plist", root);
    wfile(bp, "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>TextExec</string></dict></plist>");
    snprintf(bp, sizeof bp, "%s/TextExec.bundle/Contents/MacOS/TextExec", root);
    wfile(bp, "hello\n");

    CFURLRef bu = furl("/tmp/F32probe/Test.bundle");
    CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, bu);
    printf("BUNDLE create=%s\n", bundle ? "nonnil" : "nil");
    if (bundle) {
        CFURLRef rr;
        rr = CFBundleCopyResourceURL(bundle, CFSTR("data"), CFSTR("txt"), NULL); urlPrint("BRES data.txt", rr); if (rr) CFRelease(rr);
        rr = CFBundleCopyResourceURL(bundle, CFSTR("data.txt"), NULL, NULL); urlPrint("BRES dataNoExt", rr); if (rr) CFRelease(rr);
        rr = CFBundleCopyResourceURL(bundle, CFSTR("img"), CFSTR("png"), NULL); urlPrint("BRES img.png", rr); if (rr) CFRelease(rr);
        rr = CFBundleCopyResourceURL(bundle, CFSTR("missing"), CFSTR("txt"), NULL); urlPrint("BRES missing", rr); if (rr) CFRelease(rr);
        rr = CFBundleCopyResourceURLForLocalization(bundle, CFSTR("data"), CFSTR("txt"), NULL, CFSTR("en")); urlPrint("BRESLOC en", rr); if (rr) CFRelease(rr);
        rr = CFBundleCopyResourceURLForLocalization(bundle, CFSTR("data"), CFSTR("txt"), NULL, CFSTR("fr")); urlPrint("BRESLOC fr", rr); if (rr) CFRelease(rr);
        CFArrayRef all = CFBundleCopyResourceURLsOfType(bundle, CFSTR("txt"), NULL);
        printf("BRESALL txt count=%ld\n", all ? (long)CFArrayGetCount(all) : -1L);
        if (all) {
            for (CFIndex i = 0; i < CFArrayGetCount(all); i++) {
                CFStringRef p = CFURLCopyPath((CFURLRef)CFArrayGetValueAtIndex(all, i));
                char b[512] = "";
                if (p) { CFStringGetCString(p, b, sizeof b, kCFStringEncodingUTF8); CFRelease(p); }
                const char *base = strrchr(b, '/');
                printf("BRESALL item=%s\n", base ? base + 1 : b);
            }
            CFRelease(all);
        }
        strPrint("BLOC hello", CFBundleCopyLocalizedString(bundle, CFSTR("hello"), CFSTR("hello-def"), NULL));
        strPrint("BLOC missing", CFBundleCopyLocalizedString(bundle, CFSTR("missingkey"), CFSTR("defval"), NULL));
        CFArrayRef locs = CFArrayCreate(kCFAllocatorDefault, (const void *[]){ CFSTR("fr"), CFSTR("en") }, 2, &kCFTypeArrayCallBacks);
        strPrint("BLOCLOC fr,en", CFBundleCopyLocalizedStringForLocalizations(bundle, CFSTR("hello"), CFSTR("def"), NULL, locs));
        CFRelease(locs);
        CFArrayRef locs2 = CFArrayCreate(kCFAllocatorDefault, (const void *[]){ CFSTR("de") }, 1, &kCFTypeArrayCallBacks);
        strPrint("BLOCLOC de", CFBundleCopyLocalizedStringForLocalizations(bundle, CFSTR("hello"), CFSTR("def"), NULL, locs2));
        CFRelease(locs2);
        strPrint("BLOCLOC null", CFBundleCopyLocalizedStringForLocalizations(bundle, CFSTR("hello"), CFSTR("def"), NULL, NULL));
        strPrint("BLOCLOC enOnly", CFBundleCopyLocalizedStringForLocalizations(bundle, CFSTR("hello"), CFSTR("def"), NULL,
                   CFArrayCreate(kCFAllocatorDefault, (const void *[]){ CFSTR("en") }, 1, &kCFTypeArrayCallBacks)));
        printf("BLOAD execLoadable=%d forURL=%d\n", CFBundleIsExecutableLoadable(bundle), CFBundleIsExecutableLoadableForURL(bu));
        CFBundleRefNum rn = CFBundleOpenBundleResourceMap(bundle);
        printf("BRESMAP refNum=%d\n", (int)rn);
        if (rn) CFBundleCloseBundleResourceMap(bundle, rn);
        CFBundleRefNum rn2 = 99, rn3 = 99;
        SInt32 rc = CFBundleOpenBundleResourceFiles(bundle, &rn2, &rn3);
        printf("BRESFILES rc=%d refNum=%d locRefNum=%d\n", (int)rc, (int)rn2, (int)rn3);
        CFBundleCloseBundleResourceMap(bundle, 12345);
        printf("BCLOSE bogus ok\n");
        void *dp = CFBundleGetDataPointerForName(bundle, CFSTR("nonexistent_sym_xyz"));
        printf("BDATA missing=%s\n", dp ? "nonnil" : "nil");
        CFRelease(bundle);
    }
    printf("ARCH arm64=%d arm64e=%d x86_64=%d x86=%d arm=%d arm64_32=%d bad=%d\n",
           CFBundleIsArchitectureLoadable(CPU_TYPE_ARM64),
           CFBundleIsArchitectureLoadable((cpu_type_t)(CPU_TYPE_ARM64 | 0x80000000u)),
           CFBundleIsArchitectureLoadable(CPU_TYPE_X86_64),
           CFBundleIsArchitectureLoadable(CPU_TYPE_X86),
           CFBundleIsArchitectureLoadable(CPU_TYPE_ARM),
           CFBundleIsArchitectureLoadable(CPU_TYPE_ARM64_32),
           CFBundleIsArchitectureLoadable(9999));

    CFURLRef ne = furl("/tmp/F32probe/NoExec.bundle");
    CFBundleRef nb = CFBundleCreate(kCFAllocatorDefault, ne);
    printf("BLOAD noexec loadable=%d forURL=%d\n", nb ? CFBundleIsExecutableLoadable(nb) : -1, CFBundleIsExecutableLoadableForURL(ne));
    if (nb) CFRelease(nb);
    CFURLRef te = furl("/tmp/F32probe/TextExec.bundle");
    CFBundleRef tb = CFBundleCreate(kCFAllocatorDefault, te);
    printf("BLOAD textexec loadable=%d forURL=%d\n", tb ? CFBundleIsExecutableLoadable(tb) : -1, CFBundleIsExecutableLoadableForURL(te));
    if (tb) CFRelease(tb);
    CFURLRef fu = furl("/tmp/F32probe/Test.bundle/Contents/Resources/data.txt");
    CFURLRef mu = furl("/tmp/F32probe/nope.bundle");
    printf("BLOAD fileURL=%d missingURL=%d nullBundle=%d nullURL=%d\n",
           CFBundleIsExecutableLoadableForURL(fu),
           CFBundleIsExecutableLoadableForURL(mu),
           CFBundleIsExecutableLoadable(NULL),
           CFBundleIsExecutableLoadableForURL(NULL));
    return 0;
}
