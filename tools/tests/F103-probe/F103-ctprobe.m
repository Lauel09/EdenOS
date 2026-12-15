// SPDX-License-Identifier: MPL-2.0
// F103 host/guest differential probe for CoreText breadth 10: the blocks-based
// font registration APIs (CTFontManagerRegister/UnregisterFontURLs,
// CTFontManagerRegister/UnregisterFontDescriptors) and
// CTFontManagerGetScopeForURL.
// Usage: F103-ctprobe <font.ttf>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <dlfcn.h>

static const char *g_marker = "start";
#define MARK(name) (g_marker = (name))
static void watchdog(int sig) {
    (void)sig;
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "WATCHDOG %s\n", g_marker);
    if (n > 0) write(2, buf, (size_t)n);
    _exit(99);
}

static CFStringRef g_ps;

static CFStringRef errorDescsKey(void) {
    static CFStringRef key;
    if (key == NULL) {
        void *sym = dlsym(RTLD_DEFAULT, "kCTFontManagerErrorFontDescriptorsKey");
        if (sym) key = *(CFStringRef *)sym;
    }
    return key;
}

static int nameEq(CFStringRef name) {
    CTFontRef font = CTFontCreateWithName(name, 12, NULL);
    if (font == NULL) return 0;
    CFStringRef ps = CTFontCopyPostScriptName(font);
    int eq = ps && g_ps && CFEqual(ps, g_ps);
    if (ps) CFRelease(ps);
    CFRelease(font);
    return eq;
}

static int psNamesHas(CFStringRef name) {
    CFArrayRef names = CTFontManagerCopyAvailablePostScriptNames();
    int has = 0;
    for (CFIndex i = 0; names && i < CFArrayGetCount(names); i++)
        if (CFEqual(CFArrayGetValueAtIndex(names, i), name)) has = 1;
    if (names) CFRelease(names);
    return has;
}

static char domChar(CFStringRef domain) {
    if (domain == NULL) return '?';
    if (CFEqual(domain, kCTFontManagerErrorDomain)) return 'c';
    if (CFEqual(domain, CFSTR("NSOSStatusErrorDomain"))) return 'o';
    if (CFEqual(domain, CFSTR("NSPOSIXErrorDomain"))) return 'p';
    return 'x';
}

typedef struct { int calls, dones, lastDone; } HandlerState;
static HandlerState g_state;
static int g_errors, g_code, g_urls, g_descs;
static char g_dom = '-';

static bool recordHandler(CFArrayRef errors, bool done) {
    g_state.calls++;
    if (done) { g_state.dones++; g_state.lastDone = 1; }
    g_errors = errors ? (int)CFArrayGetCount(errors) : -1;
    if (g_errors > 0) {
        CFErrorRef error = (CFErrorRef)CFArrayGetValueAtIndex(errors, 0);
        g_code = (int)CFErrorGetCode(error);
        g_dom = domChar(CFErrorGetDomain(error));
        CFDictionaryRef info = CFErrorCopyUserInfo(error);
        if (info) {
            CFTypeRef value = CFDictionaryGetValue(info, kCTFontManagerErrorFontURLsKey);
            if (value && CFGetTypeID(value) == CFArrayGetTypeID()) g_urls = (int)CFArrayGetCount((CFArrayRef)value);
            CFStringRef dk = errorDescsKey();
            value = dk ? CFDictionaryGetValue(info, dk) : NULL;
            if (value && CFGetTypeID(value) == CFArrayGetTypeID()) g_descs = (int)CFArrayGetCount((CFArrayRef)value);
            CFRelease(info);
        }
    }
    return true;
}

static void resetState(void) {
    memset(&g_state, 0, sizeof(g_state));
    g_errors = 0; g_code = 0; g_urls = 0; g_descs = 0; g_dom = '-';
}

static void printState(const char *tag) {
    printf("%s calls=%d dones=%d lastdone=%d errs=%d dom=%c code=%d urls=%d descs=%d\n",
           tag, g_state.calls, g_state.dones, g_state.lastDone, g_errors, g_dom, g_code, g_urls, g_descs);
    fflush(stdout);
}

static void registerURLs(const char *tag, CFArrayRef urls, CTFontManagerScope scope, bool enabled) {
    resetState();
    CTFontManagerRegisterFontURLs(urls, scope, enabled, ^bool(CFArrayRef errors, bool done) {
        return recordHandler(errors, done);
    });
    printState(tag);
}

static void unregisterURLs(const char *tag, CFArrayRef urls) {
    resetState();
    CTFontManagerUnregisterFontURLs(urls, kCTFontManagerScopeProcess, ^bool(CFArrayRef errors, bool done) {
        return recordHandler(errors, done);
    });
    printState(tag);
}

static void registerDescs(const char *tag, CFArrayRef descs, bool enabled) {
    resetState();
    CTFontManagerRegisterFontDescriptors(descs, kCTFontManagerScopeProcess, enabled, ^bool(CFArrayRef errors, bool done) {
        return recordHandler(errors, done);
    });
    printState(tag);
}

static void unregisterDescs(const char *tag, CFArrayRef descs) {
    resetState();
    CTFontManagerUnregisterFontDescriptors(descs, kCTFontManagerScopeProcess, ^bool(CFArrayRef errors, bool done) {
        return recordHandler(errors, done);
    });
    printState(tag);
}

int main(int argc, char **argv) {
    signal(SIGALRM, watchdog);
    alarm(60);
    if (argc < 2) { printf("usage: F103-ctprobe <font>\n"); return 2; }
    NSString *path = [NSString stringWithUTF8String:argv[1]];
    NSURL *url = [NSURL fileURLWithPath:path];
    NSString *tmp = NSTemporaryDirectory();
    NSURL *missing = [NSURL fileURLWithPath:[tmp stringByAppendingPathComponent:@"f103-missing.ttf"]];
    NSString *nonfontPath = [tmp stringByAppendingPathComponent:@"f103-notafont.txt"];
    [@"not a font" writeToFile:nonfontPath atomically:YES encoding:NSUTF8StringEncoding error:NULL];
    NSURL *nonfont = [NSURL fileURLWithPath:nonfontPath];

    MARK("descriptor");
    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL((CFURLRef)url);
    printf("descs=%ld\n", descs ? (long)CFArrayGetCount(descs) : -1L);
    CTFontDescriptorRef desc = descs && CFArrayGetCount(descs) > 0 ? (CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, 0) : NULL;
    g_ps = desc ? (CFStringRef)CTFontDescriptorCopyAttribute(desc, kCTFontNameAttribute) : NULL;
    {
        char buf[128] = "";
        if (g_ps) CFStringGetCString(g_ps, buf, sizeof(buf), kCFStringEncodingUTF8);
        printf("psname=%s\n", buf);
    }

    MARK("initial");
    printf("scope-initial=%u\n", (unsigned)CTFontManagerGetScopeForURL((CFURLRef)url));
    printf("eq-initial=%d\n", nameEq(g_ps));
    printf("psnames-initial=%d\n", psNamesHas(g_ps));

    MARK("reg-url");
    registerURLs("reg-url", (CFArrayRef)@[url], kCTFontManagerScopeProcess, true);
    printf("eq-reg=%d\n", nameEq(g_ps));
    printf("scope-reg=%u\n", (unsigned)CTFontManagerGetScopeForURL((CFURLRef)url));
    printf("psnames-reg=%d\n", psNamesHas(g_ps));

    MARK("reg-url-dup");
    registerURLs("reg-url-dup", (CFArrayRef)@[url], kCTFontManagerScopeProcess, true);

    MARK("unreg-url");
    unregisterURLs("unreg-url", (CFArrayRef)@[url]);
    printf("eq-unreg=%d\n", nameEq(g_ps));
    printf("scope-unreg=%u\n", (unsigned)CTFontManagerGetScopeForURL((CFURLRef)url));
    printf("psnames-unreg=%d\n", psNamesHas(g_ps));

    MARK("unreg-url-again");
    unregisterURLs("unreg-url-again", (CFArrayRef)@[url]);

    MARK("reg-dup-array");
    registerURLs("reg-dup-array", (CFArrayRef)@[url, url], kCTFontManagerScopeProcess, true);
    printf("eq-dup-array=%d\n", nameEq(g_ps));
    unregisterURLs("unreg-dup-array", (CFArrayRef)@[url]);

    MARK("reg-url-disabled");
    registerURLs("reg-url-disabled", (CFArrayRef)@[url], kCTFontManagerScopeProcess, false);
    printf("eq-disabled=%d\n", nameEq(g_ps));
    printf("scope-disabled=%u\n", (unsigned)CTFontManagerGetScopeForURL((CFURLRef)url));
    unregisterURLs("unreg-url-disabled", (CFArrayRef)@[url]);

    MARK("reg-url-missing");
    registerURLs("reg-url-missing", (CFArrayRef)@[missing], kCTFontManagerScopeProcess, true);

    MARK("reg-url-nonfont");
    registerURLs("reg-url-nonfont", (CFArrayRef)@[nonfont], kCTFontManagerScopeProcess, true);

    MARK("reg-url-scope-none");
    registerURLs("reg-url-none", (CFArrayRef)@[url], kCTFontManagerScopeNone, true);
    printf("eq-none=%d\n", nameEq(g_ps));

    MARK("reg-two");
    registerURLs("reg-two", (CFArrayRef)@[url, missing], kCTFontManagerScopeProcess, true);
    printf("eq-two=%d\n", nameEq(g_ps));
    unregisterURLs("unreg-two", (CFArrayRef)@[url]);

    MARK("reg-desc");
    registerDescs("reg-desc", (CFArrayRef)@[(id)desc], true);
    printf("eq-desc=%d\n", nameEq(g_ps));
    registerDescs("reg-desc-dup", (CFArrayRef)@[(id)desc], true);
    unregisterDescs("unreg-desc", (CFArrayRef)@[(id)desc]);
    printf("eq-unreg-desc=%d\n", nameEq(g_ps));

    MARK("reg-desc-no-url");
    {
        NSData *data = [NSData dataWithContentsOfFile:path];
        CTFontDescriptorRef bare = data ? CTFontManagerCreateFontDescriptorFromData((CFDataRef)data) : NULL;
        printf("bare-desc=%d\n", bare != NULL);
        if (bare) {
            registerDescs("reg-desc-no-url", (CFArrayRef)@[(id)bare], true);
            CFRelease(bare);
        }
    }

    MARK("empty-urls");
    registerURLs("empty-urls", (CFArrayRef)@[], kCTFontManagerScopeProcess, true);
    unregisterURLs("empty-urls-unreg", (CFArrayRef)@[]);

    MARK("empty-descs");
    registerDescs("empty-descs", (CFArrayRef)@[], true);

    MARK("handler-false");
    resetState();
    CTFontManagerRegisterFontURLs((CFArrayRef)@[url], kCTFontManagerScopeProcess, true, ^bool(CFArrayRef errors, bool done) {
        recordHandler(errors, done);
        return false;
    });
    printState("handler-false");
    printf("eq-handler-false=%d\n", nameEq(g_ps));
    unregisterURLs("unreg-handler-false", (CFArrayRef)@[url]);

    MARK("null-handler");
    CTFontManagerRegisterFontURLs((CFArrayRef)@[url], kCTFontManagerScopeProcess, true, NULL);
    printf("eq-null-handler=%d\n", nameEq(g_ps));
    printf("scope-null-handler=%u\n", (unsigned)CTFontManagerGetScopeForURL((CFURLRef)url));
    CTFontManagerUnregisterFontURLs((CFArrayRef)@[url], kCTFontManagerScopeProcess, NULL);
    printf("scope-null-unreg=%u\n", (unsigned)CTFontManagerGetScopeForURL((CFURLRef)url));

    MARK("done");
    printf("done\n");
    return 0;
}
