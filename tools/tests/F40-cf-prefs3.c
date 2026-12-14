/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static void *handle(void) {
    static void *h = NULL;
    if (!h) h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_NOW | RTLD_GLOBAL);
    return h;
}
static void *sym(const char *n) { void *h = handle(); void *s = h ? dlsym(h, n) : NULL; if (!s) s = dlsym(RTLD_DEFAULT, n); return s; }

#define APP "com.eden.f40contprobe"
static char contdir[512];

static void listrec(const char *base, const char *rel) {
    char path[1024]; snprintf(path, sizeof path, "%s/%s", base, rel);
    DIR *d = opendir(path); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char r[1024]; snprintf(r, sizeof r, "%s/%s", rel, e->d_name);
        char p2[1024]; snprintf(p2, sizeof p2, "%s/%s", base, r);
        struct stat st;
        if (stat(p2, &st) == 0 && S_ISDIR(st.st_mode)) listrec(base, r);
        else printf("file %s\n", r);
    }
    closedir(d);
}

static void setup(void) {
    const char *base = getenv("TMPDIR"); if (!base || !*base) base = "/tmp";
    snprintf(contdir, sizeof contdir, "%s/f40contXXXXXX", base);
    if (!mkdtemp(contdir)) { perror("mkdtemp"); exit(2); }
    CFPreferencesSetValue(CFSTR("f40k1"), NULL, CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
}

static void pv(const char *name, CFTypeRef v) {
    if (!v) { printf("%s = NULL\n", name); return; }
    if (CFGetTypeID(v) == CFStringGetTypeID()) { char b[256]; b[0]=0; CFStringGetCString((CFStringRef)v, b, sizeof b, kCFStringEncodingUTF8); printf("%s = str:%s\n", name, b); }
    else printf("%s = other-type:%lu\n", name, (unsigned long)CFGetTypeID(v));
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *m = argc > 1 ? argv[1] : "?";
    setup();
    CFStringRef appS = CFSTR(APP);
    CFStringRef user = kCFPreferencesCurrentUser, host = kCFPreferencesAnyHost;
    CFStringRef contS = CFStringCreateWithCString(kCFAllocatorDefault, contdir, kCFStringEncodingUTF8);
    typedef CFPropertyListRef (*CopyValFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
    typedef void (*SetValFn)(CFStringRef, CFPropertyListRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
    typedef Boolean (*SyncFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
    CopyValFn copyVal = (CopyValFn)sym("_CFPreferencesCopyValueWithContainer");
    SetValFn setVal = (SetValFn)sym("_CFPreferencesSetValueWithContainer");
    SyncFn syncC = (SyncFn)sym("_CFPreferencesSynchronizeWithContainer");

    if (!strcmp(m, "has3")) {
        typedef Boolean (*Fn)(CFStringRef, CFStringRef, CFStringRef);
        Fn f = (Fn)sym("_CFPreferencesHasAppValue");
        CFPreferencesSetAppValue(CFSTR("f40k1"), CFSTR("v1"), appS);
        printf("has3-present-cont = %s\n", f(CFSTR("f40k1"), appS, contS) ? "true" : "false");
        printf("has3-missing-cont = %s\n", f(CFSTR("f40nope"), appS, contS) ? "true" : "false");
        printf("has3-present-null = %s\n", f(CFSTR("f40k1"), appS, NULL) ? "true" : "false");
        CFPreferencesSetAppValue(CFSTR("f40k1"), NULL, appS);
        CFPreferencesAppSynchronize(appS);
    } else if (!strcmp(m, "has4")) {
        typedef Boolean (*Fn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
        Fn f = (Fn)sym("_CFPreferencesHasAppValue");
        CFPreferencesSetAppValue(CFSTR("f40k1"), CFSTR("v1"), appS);
        printf("has4-present-cont-null = %s\n", f(CFSTR("f40k1"), appS, contS, NULL) ? "true" : "false");
        printf("has4-missing-cont-null = %s\n", f(CFSTR("f40nope"), appS, contS, NULL) ? "true" : "false");
        printf("has4-present-null-null = %s\n", f(CFSTR("f40k1"), appS, NULL, NULL) ? "true" : "false");
        CFPreferencesSetAppValue(CFSTR("f40k1"), NULL, appS);
        CFPreferencesAppSynchronize(appS);
    } else if (!strcmp(m, "hasswap")) {
        typedef Boolean (*Fn)(CFStringRef, CFStringRef);
        Fn f = (Fn)sym("_CFPreferencesHasAppValue");
        CFPreferencesSetAppValue(CFSTR("f40k1"), CFSTR("v1"), appS);
        printf("hasswap-app-key = %s\n", f(appS, CFSTR("f40k1")) ? "true" : "false");
        CFPreferencesSetAppValue(CFSTR("f40k1"), NULL, appS);
        CFPreferencesAppSynchronize(appS);
    } else if (!strcmp(m, "conturl")) {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)contdir, strlen(contdir), true);
        if (setVal) setVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, (CFStringRef)url);
        pv("conturl-copy", copyVal ? copyVal(CFSTR("f40k1"), appS, user, host, (CFStringRef)url) : NULL);
        Boolean ok = syncC ? syncC(appS, user, host, (CFStringRef)url) : false;
        printf("conturl-sync = %s\n", ok ? "true" : "false");
        listrec(contdir, "");
    } else if (!strcmp(m, "contstr")) {
        if (setVal) setVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, contS);
        pv("contstr-copy", copyVal ? copyVal(CFSTR("f40k1"), appS, user, host, contS) : NULL);
        Boolean ok = syncC ? syncC(appS, user, host, contS) : false;
        printf("contstr-sync = %s\n", ok ? "true" : "false");
        char sub[1024]; snprintf(sub, sizeof sub, "%s/Library/Preferences", contdir);
        CFStringRef subS = CFStringCreateWithCString(kCFAllocatorDefault, sub, kCFStringEncodingUTF8);
        Boolean ok2 = syncC ? syncC(appS, user, host, subS) : false;
        printf("contsub-sync = %s\n", ok2 ? "true" : "false");
        listrec(contdir, "");
    } else if (!strcmp(m, "appsynccont")) {
        typedef Boolean (*Fn4)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
        Fn4 f = (Fn4)sym("_CFPreferencesAppSynchronizeWithContainer");
        if (setVal) setVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, contS);
        Boolean r = f ? f(appS, user, host, contS) : false;
        printf("appsync4-cont = %s\n", r ? "true" : "false");
        Boolean r2 = f ? f(appS, user, host, NULL) : false;
        printf("appsync4-nullcont = %s\n", r2 ? "true" : "false");
        listrec(contdir, "");
    }
    printf("PROBE-DONE\n");
    return 0;
}
