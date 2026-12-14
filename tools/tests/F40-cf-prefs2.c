/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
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
static CFStringRef contS;

static void setup(void) {
    const char *base = getenv("TMPDIR"); if (!base || !*base) base = "/tmp";
    snprintf(contdir, sizeof contdir, "%s/f40contXXXXXX", base);
    if (!mkdtemp(contdir)) { perror("mkdtemp"); exit(2); }
    contS = CFStringCreateWithCString(kCFAllocatorDefault, contdir, kCFStringEncodingUTF8);
    CFPreferencesSetValue(CFSTR("f40k1"), NULL, CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
}

static void printval(const char *name, CFTypeRef v) {
    if (!v) { printf("%s = NULL\n", name); return; }
    CFStringRef d = CFCopyDescription(v);
    char buf[1024]; buf[0] = 0;
    if (d) { if (!CFStringGetCString(d, buf, sizeof buf, kCFStringEncodingUTF8)) snprintf(buf, sizeof buf, "?"); CFRelease(d); }
    printf("%s = %s\n", name, buf);
}

typedef CFPropertyListRef (*CopyValFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef void (*SetValFn)(CFStringRef, CFPropertyListRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef Boolean (*SyncFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);

static CopyValFn pCopyVal;
static SetValFn pSetVal;

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *m = argc > 1 ? argv[1] : "?";
    setup();
    CFStringRef appS = CFSTR(APP);
    CFStringRef user = kCFPreferencesCurrentUser, host = kCFPreferencesAnyHost;
    pCopyVal = (CopyValFn)sym("_CFPreferencesCopyValueWithContainer");
    pSetVal = (SetValFn)sym("_CFPreferencesSetValueWithContainer");
    printf("syms copyval=%s setval=%s\n", pCopyVal ? "yes" : "no", pSetVal ? "yes" : "no");

    if (!strcmp(m, "hasapp")) {
        typedef Boolean (*Fn)(CFStringRef, CFStringRef);
        Fn has = (Fn)sym("_CFPreferencesHasAppValue");
        printf("hasapp-sym = %s\n", has ? "yes" : "no");
        if (!has) return 0;
        CFPreferencesSetAppValue(CFSTR("f40k1"), CFSTR("v1"), appS);
        printf("has-present = %s\n", has(CFSTR("f40k1"), appS) ? "true" : "false");
        printf("has-missing = %s\n", has(CFSTR("f40nope"), appS) ? "true" : "false");
        CFPreferencesSetAppValue(CFSTR("f40k1"), NULL, appS);
        CFPreferencesAppSynchronize(appS);
        printf("has-after-remove = %s\n", has(CFSTR("f40k1"), appS) ? "true" : "false");
    } else if (!strcmp(m, "boolval")) {
        typedef Boolean (*Fn)(CFPropertyListRef, Boolean *);
        Fn gb = (Fn)sym("_CFPreferencesGetBooleanValueWithValue");
        printf("boolval-sym = %s\n", gb ? "yes" : "no");
        if (!gb) return 0;
        struct { const char *name; CFTypeRef v; } cases[16];
        int i = 0; Boolean valid;
        cases[i].name = "true-bool"; cases[i++].v = kCFBooleanTrue;
        cases[i].name = "false-bool"; cases[i++].v = kCFBooleanFalse;
        int one = 1, zero = 0, two = 2, neg = -3; double d = 1.5;
        cases[i].name = "num1"; cases[i++].v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &one);
        cases[i].name = "num0"; cases[i++].v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &zero);
        cases[i].name = "num2"; cases[i++].v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &two);
        cases[i].name = "numneg"; cases[i++].v = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &neg);
        cases[i].name = "numdouble"; cases[i++].v = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &d);
        cases[i].name = "strtrue"; cases[i++].v = CFSTR("true");
        cases[i].name = "strYES"; cases[i++].v = CFSTR("YES");
        cases[i].name = "str1"; cases[i++].v = CFSTR("1");
        cases[i].name = "str0"; cases[i++].v = CFSTR("0");
        cases[i].name = "strfalse"; cases[i++].v = CFSTR("false");
        cases[i].name = "strjunk"; cases[i++].v = CFSTR("junk");
        cases[i].name = "strempty"; cases[i++].v = CFSTR("");
        for (int j = 0; j < i; j++) {
            valid = true;
            Boolean r = gb(cases[j].v, &valid);
            printf("boolval-%s = %s valid=%s\n", cases[j].name, r ? "true" : "false", valid ? "true" : "false");
        }
        valid = true;
        Boolean r = gb(NULL, &valid);
        printf("boolval-null = %s valid=%s\n", r ? "true" : "false", valid ? "true" : "false");
    } else if (!strcmp(m, "nocache")) {
        typedef CFPropertyListRef (*Fn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
        Fn nc = (Fn)sym("_CFPreferencesCopyValueNoCache");
        printf("nocache-sym = %s\n", nc ? "yes" : "no");
        if (!nc) return 0;
        CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("v1"), appS, user, host);
        CFPreferencesSynchronize(appS, user, host);
        printval("nocache-v1", nc(CFSTR("f40k1"), appS, user, host));
        /* mutate the on-disk plist behind the cache, then read no-cache */
        CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("v2"), appS, user, host);
        printval("nocache-after-set-v2syncpending", nc(CFSTR("f40k1"), appS, user, host));
        CFPreferencesSynchronize(appS, user, host);
        printval("nocache-after-sync", nc(CFSTR("f40k1"), appS, user, host));
        printval("cache-after-sync", CFPreferencesCopyValue(CFSTR("f40k1"), appS, user, host));
        CFPreferencesSetValue(CFSTR("f40k1"), NULL, appS, user, host);
        CFPreferencesSynchronize(appS, user, host);
        printval("nocache-after-remove", nc(CFSTR("f40k1"), appS, user, host));
    } else if (!strcmp(m, "intcont")) {
        typedef CFIndex (*Fn)(CFStringRef, CFStringRef, CFStringRef, Boolean *);
        Fn gi = (Fn)sym("_CFPreferencesGetAppIntegerValueWithContainer");
        printf("intcont-sym = %s\n", gi ? "yes" : "no");
        if (!gi) return 0;
        typedef void (*SetAppFn)(CFStringRef, CFPropertyListRef, CFStringRef, CFStringRef);
        SetAppFn sa = (SetAppFn)sym("_CFPreferencesSetAppValueWithContainer");
        int n42 = 42, n0 = 0; double dd = 2.9;
        if (sa) {
            sa(CFSTR("f40k1"), CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &n42), appS, contS);
            Boolean v = false; CFIndex r = gi(CFSTR("f40k1"), appS, contS, &v);
            printf("intcont-42 = %ld valid=%s\n", (long)r, v ? "true" : "false");
            sa(CFSTR("f40k1"), CFSTR("17"), appS, contS);
            v = false; r = gi(CFSTR("f40k1"), appS, contS, &v);
            printf("intcont-str17 = %ld valid=%s\n", (long)r, v ? "true" : "false");
            sa(CFSTR("f40k1"), CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dd), appS, contS);
            v = true; r = gi(CFSTR("f40k1"), appS, contS, &v);
            printf("intcont-double = %ld valid=%s\n", (long)r, v ? "true" : "false");
            sa(CFSTR("f40k1"), NULL, appS, contS);
            v = true; r = gi(CFSTR("f40k1"), appS, contS, &v);
            printf("intcont-missing = %ld valid=%s\n", (long)r, v ? "true" : "false");
            v = true; r = gi(CFSTR("f40k1"), appS, NULL, &v);
            printf("intcont-nullcont-missing = %ld valid=%s\n", (long)r, v ? "true" : "false");
        }
    } else if (!strcmp(m, "appsync2") || !strcmp(m, "appsync4")) {
        typedef Boolean (*Fn2)(CFStringRef, CFStringRef);
        typedef Boolean (*Fn4)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
        if (pSetVal) pSetVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, contS);
        if (!strcmp(m, "appsync2")) {
            Fn2 f = (Fn2)sym("_CFPreferencesAppSynchronizeWithContainer");
            printf("appsync2-sym = %s\n", f ? "yes" : "no");
            if (f) { Boolean r = f(appS, contS); printf("appsync2 = %s\n", r ? "true" : "false"); }
        } else {
            Fn4 f = (Fn4)sym("_CFPreferencesAppSynchronizeWithContainer");
            printf("appsync4-sym = %s\n", f ? "yes" : "no");
            if (f) { Boolean r = f(appS, user, host, contS); printf("appsync4 = %s\n", r ? "true" : "false"); }
        }
        char p[1024]; snprintf(p, sizeof p, "%s/Library/Preferences/%s.plist", contdir, APP);
        struct stat st; printf("plist-after-appsync = %s\n", stat(p, &st) == 0 ? "yes" : "no");
    } else if (!strcmp(m, "suite")) {
        typedef void (*Fn)(CFStringRef, CFStringRef, CFStringRef);
        Fn add = (Fn)sym("_CFPreferencesAddSuitePreferencesToAppWithContainer");
        Fn rem = (Fn)sym("_CFPreferencesRemoveSuitePreferencesFromAppWithContainer");
        printf("suite-add-sym = %s remove-sym = %s\n", add ? "yes" : "no", rem ? "yes" : "no");
        if (!add) return 0;
        /* suite domain holds a value; app container reads should then see it */
        CFPreferencesSetValue(CFSTR("f40suitekey"), CFSTR("suiteval"), CFSTR("com.eden.f40suite"), user, host);
        CFPreferencesSynchronize(CFSTR("com.eden.f40suite"), user, host);
        add(appS, CFSTR("com.eden.f40suite"), contS);
        typedef CFPropertyListRef (*CopyAppFn)(CFStringRef, CFStringRef, CFStringRef);
        CopyAppFn ca = (CopyAppFn)sym("_CFPreferencesCopyAppValueWithContainer");
        printval("suite-copyapp-cont", ca ? ca(CFSTR("f40suitekey"), appS, contS) : NULL);
        char p[1024]; snprintf(p, sizeof p, "%s/Library/Preferences/%s.plist", contdir, APP);
        struct stat st; printf("appplist-after-addsuite = %s\n", stat(p, &st) == 0 ? "yes" : "no");
        if (rem) {
            rem(appS, CFSTR("com.eden.f40suite"), contS);
            printval("suite-copyapp-after-remove", ca ? ca(CFSTR("f40suitekey"), appS, contS) : NULL);
        }
        CFPreferencesSetValue(CFSTR("f40suitekey"), NULL, CFSTR("com.eden.f40suite"), user, host);
        CFPreferencesSynchronize(CFSTR("com.eden.f40suite"), user, host);
    } else if (!strcmp(m, "ismanaged")) {
        typedef Boolean (*Fn2)(CFStringRef, CFStringRef);
        Fn2 f = (Fn2)sym("_CFPreferencesIsManaged");
        printf("ismanaged-sym = %s\n", f ? "yes" : "no");
        if (!f) return 0;
        CFPreferencesSetAppValue(CFSTR("f40k1"), CFSTR("v1"), appS);
        printf("ismanaged-k1-app = %s\n", f(CFSTR("f40k1"), appS) ? "true" : "false");
        CFPreferencesSetAppValue(CFSTR("f40k1"), NULL, appS);
        CFPreferencesAppSynchronize(appS);
    } else if (!strcmp(m, "contbase")) {
        typedef Boolean (*SyncFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
        SyncFn sy = (SyncFn)sym("_CFPreferencesSynchronizeWithContainer");
        if (pSetVal) pSetVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, contS);
        printval("contbase-copy", pCopyVal ? pCopyVal(CFSTR("f40k1"), appS, user, host, contS) : NULL);
        Boolean ok = sy ? sy(appS, user, host, contS) : false;
        printf("contbase-sync = %s\n", ok ? "true" : "false");
        char p[1024]; snprintf(p, sizeof p, "%s/Library/Preferences/%s.plist", contdir, APP);
        struct stat st; printf("contbase-plist = %s\n", stat(p, &st) == 0 ? "yes" : "no");
        CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("normal"), appS, user, host);
        CFPreferencesSynchronize(appS, user, host);
        printval("contbase-nullcont", pCopyVal ? pCopyVal(CFSTR("f40k1"), appS, user, host, NULL) : NULL);
        CFPreferencesSetValue(CFSTR("f40k1"), NULL, appS, user, host);
        CFPreferencesSynchronize(appS, user, host);
    }
    printf("PROBE-DONE\n");
    return 0;
}
