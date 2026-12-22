/* SPDX-License-Identifier: MPL-2.0 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef CFPropertyListRef (*CopyValFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef void (*SetValFn)(CFStringRef, CFPropertyListRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef Boolean (*SyncFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef CFPropertyListRef (*CopyAppFn)(CFStringRef, CFStringRef, CFStringRef);
typedef void (*SetAppFn)(CFStringRef, CFPropertyListRef, CFStringRef, CFStringRef);
typedef Boolean (*GetBoolFn)(CFStringRef, CFStringRef, CFStringRef, Boolean *);
typedef CFIndex (*GetIntFn)(CFStringRef, CFStringRef, CFStringRef, Boolean *);
typedef CFArrayRef (*CopyKeysFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef CFDictionaryRef (*CopyMultiFn)(CFArrayRef, CFStringRef, CFStringRef, CFStringRef, CFStringRef);
typedef void (*FlushFn)(CFStringRef);
typedef Boolean (*HasFn)(CFStringRef, CFStringRef, CFStringRef);
typedef Boolean (*BoolValFn)(CFPropertyListRef, Boolean *);
typedef CFPropertyListRef (*NoCacheFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);

static CopyValFn pCopyVal;
static SetValFn pSetVal;
static SyncFn pSync;
static CopyAppFn pCopyApp;
static SetAppFn pSetApp;
static GetBoolFn pGetBool;
static GetIntFn pGetInt;
static CopyKeysFn pCopyKeys;
static CopyMultiFn pCopyMulti;
static FlushFn pFlush;
static HasFn pHas;
static BoolValFn pBoolVal;
static NoCacheFn pNoCache;
static SyncFn pAppSync;

#define APP "com.eden.f40contprobe"
static char contdir[512];

static void *resolve1(const char *n) {
    void *s = dlsym(RTLD_DEFAULT, n);
    if (s) return s;
    void *h = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_NOW | RTLD_GLOBAL);
    return h ? dlsym(h, n) : NULL;
}

static void resolve(void) {
    pCopyVal = (CopyValFn)resolve1("_CFPreferencesCopyValueWithContainer");
    pSetVal = (SetValFn)resolve1("_CFPreferencesSetValueWithContainer");
    pSync = (SyncFn)resolve1("_CFPreferencesSynchronizeWithContainer");
    pCopyApp = (CopyAppFn)resolve1("_CFPreferencesCopyAppValueWithContainer");
    pSetApp = (SetAppFn)resolve1("_CFPreferencesSetAppValueWithContainer");
    pGetBool = (GetBoolFn)resolve1("_CFPreferencesGetAppBooleanValueWithContainer");
    pGetInt = (GetIntFn)resolve1("_CFPreferencesGetAppIntegerValueWithContainer");
    pCopyKeys = (CopyKeysFn)resolve1("_CFPreferencesCopyKeyListWithContainer");
    pCopyMulti = (CopyMultiFn)resolve1("_CFPreferencesCopyMultipleWithContainer");
    pFlush = (FlushFn)resolve1("_CFPreferencesFlushCachesForIdentifier");
    pHas = (HasFn)resolve1("_CFPreferencesHasAppValue");
    pBoolVal = (BoolValFn)resolve1("_CFPreferencesGetBooleanValueWithValue");
    pNoCache = (NoCacheFn)resolve1("_CFPreferencesCopyValueNoCache");
    pAppSync = (SyncFn)resolve1("_CFPreferencesAppSynchronizeWithContainer");
    printf("sym-copyval = %s\n", pCopyVal ? "yes" : "no");
    printf("sym-setval = %s\n", pSetVal ? "yes" : "no");
    printf("sym-sync = %s\n", pSync ? "yes" : "no");
    printf("sym-copyapp = %s\n", pCopyApp ? "yes" : "no");
    printf("sym-setapp = %s\n", pSetApp ? "yes" : "no");
    printf("sym-getbool = %s\n", pGetBool ? "yes" : "no");
    printf("sym-getint = %s\n", pGetInt ? "yes" : "no");
    printf("sym-copykeys = %s\n", pCopyKeys ? "yes" : "no");
    printf("sym-copymulti = %s\n", pCopyMulti ? "yes" : "no");
    printf("sym-flush = %s\n", pFlush ? "yes" : "no");
    printf("sym-hasapp = %s\n", pHas ? "yes" : "no");
    printf("sym-boolval = %s\n", pBoolVal ? "yes" : "no");
    printf("sym-nocache = %s\n", pNoCache ? "yes" : "no");
    printf("sym-appsynccont = %s\n", pAppSync ? "yes" : "no");
}

static void printval(const char *name, CFTypeRef v) {
    if (!v) { printf("%s = NULL\n", name); return; }
    CFTypeID tid = CFGetTypeID(v);
    if (tid == CFStringGetTypeID()) {
        char buf[512]; buf[0] = 0;
        if (!CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8)) snprintf(buf, sizeof buf, "?");
        printf("%s = str:%s\n", name, buf);
    } else if (tid == CFBooleanGetTypeID()) {
        printf("%s = bool:%s\n", name, v == kCFBooleanTrue ? "true" : "false");
    } else if (tid == CFNumberGetTypeID()) {
        long long iv = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &iv);
        printf("%s = num:%lld\n", name, iv);
    } else if (tid == CFDictionaryGetTypeID()) {
        printf("%s = dict:%ld\n", name, (long)CFDictionaryGetCount((CFDictionaryRef)v));
    } else {
        printf("%s = other\n", name);
    }
}

static void printkeys(const char *name, CFArrayRef arr) {
    if (!arr) { printf("%s = NULL\n", name); return; }
    CFIndex n = CFArrayGetCount(arr);
    char (*bufs)[128] = calloc(n ? n : 1, sizeof *bufs);
    const char **names = calloc(n ? n : 1, sizeof(char *));
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef s = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
        if (s && CFGetTypeID(s) == CFStringGetTypeID()) { if (!CFStringGetCString(s, bufs[i], sizeof bufs[i], kCFStringEncodingUTF8)) snprintf(bufs[i], 128, "?"); }
        else snprintf(bufs[i], 128, "?");
        names[i] = bufs[i];
    }
    for (CFIndex i = 0; i < n; i++) for (CFIndex j = i + 1; j < n; j++)
        if (strcmp(names[i], names[j]) > 0) { const char *t = names[i]; names[i] = names[j]; names[j] = t; }
    printf("%s = [", name);
    for (CFIndex i = 0; i < n; i++) printf("%s%s", i ? "," : "", names[i]);
    printf("]\n");
    free(names); free(bufs);
    CFRelease(arr);
}

static void setup(void) {
    const char *base = getenv("TMPDIR"); if (!base || !*base) base = "/tmp";
    snprintf(contdir, sizeof contdir, "%s/f40contXXXXXX", base);
    if (!mkdtemp(contdir)) { perror("mkdtemp"); exit(2); }
    CFPreferencesSetValue(CFSTR("f40k1"), NULL, CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSetValue(CFSTR("f40k2"), NULL, CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(CFSTR(APP), kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
}

static void boolcase(const char *name, CFTypeRef v) {
    Boolean valid = true;
    Boolean r = pBoolVal ? pBoolVal(v, &valid) : false;
    printf("boolval-%s = %s valid=%s\n", name, r ? "true" : "false", valid ? "true" : "false");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    setup();
    resolve();
    CFStringRef appS = CFSTR(APP);
    CFStringRef contS = CFStringCreateWithCString(kCFAllocatorDefault, contdir, kCFStringEncodingUTF8);
    CFStringRef user = kCFPreferencesCurrentUser, host = kCFPreferencesAnyHost;

    if (pSetVal) pSetVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, contS);
    printval("copy-cont-k1", pCopyVal ? pCopyVal(CFSTR("f40k1"), appS, user, host, contS) : NULL);
    printval("copyapp-cont-k1", pCopyApp ? pCopyApp(CFSTR("f40k1"), appS, contS) : NULL);
    printval("copy-normal-k1", CFPreferencesCopyValue(CFSTR("f40k1"), appS, user, host));

    int n42 = 42;
    CFNumberRef num42 = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &n42);
    if (pSetApp) pSetApp(CFSTR("f40k2"), num42, appS, contS);
    CFRelease(num42);
    Boolean validB = false, validI = false;
    Boolean b = pGetBool ? pGetBool(CFSTR("f40k2"), appS, contS, &validB) : false;
    printf("bool-cont-k2 = %s valid=%s\n", b ? "true" : "false", validB ? "true" : "false");
    CFIndex iv = pGetInt ? pGetInt(CFSTR("f40k2"), appS, contS, &validI) : -999;
    printf("int-cont-k2 = %ld valid=%s\n", (long)iv, validI ? "true" : "false");
    if (pSetApp) pSetApp(CFSTR("f40k1"), CFSTR("17"), appS, contS);
    validI = false;
    iv = pGetInt ? pGetInt(CFSTR("f40k1"), appS, contS, &validI) : -999;
    printf("int-cont-str17 = %ld valid=%s\n", (long)iv, validI ? "true" : "false");
    double dd = 2.9;
    CFNumberRef numd = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &dd);
    if (pSetApp) pSetApp(CFSTR("f40k1"), numd, appS, contS);
    CFRelease(numd);
    validI = true;
    iv = pGetInt ? pGetInt(CFSTR("f40k1"), appS, contS, &validI) : -999;
    printf("int-cont-double = %ld valid=%s\n", (long)iv, validI ? "true" : "false");
    if (pSetApp) { pSetApp(CFSTR("f40k1"), NULL, appS, contS); pSetApp(CFSTR("f40k2"), NULL, appS, contS); }

    if (pSetVal) { pSetVal(CFSTR("f40k1"), CFSTR("v1"), appS, user, host, contS); pSetVal(CFSTR("f40k9"), CFSTR("v9"), appS, user, host, contS); }
    printkeys("keylist-cont", pCopyKeys ? pCopyKeys(appS, user, host, contS) : NULL);
    CFDictionaryRef multi = pCopyMulti ? pCopyMulti(NULL, appS, user, host, contS) : NULL;
    if (multi) { printf("multiple-count = %ld\n", (long)CFDictionaryGetCount(multi)); CFRelease(multi); }
    else printf("multiple-count = NULL\n");

    CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("normal"), appS, user, host);
    CFPreferencesSynchronize(appS, user, host);
    printval("copy-nullcont-k1", pCopyVal ? pCopyVal(CFSTR("f40k1"), appS, user, host, NULL) : NULL);
    printval("copyapp-nullcont-k1", pCopyApp ? pCopyApp(CFSTR("f40k1"), appS, NULL) : NULL);
    Boolean validN = false;
    Boolean bn = pGetBool ? pGetBool(CFSTR("f40k1"), appS, NULL, &validN) : false;
    printf("bool-nullcont-k1 = %s valid=%s\n", bn ? "true" : "false", validN ? "true" : "false");
    if (pSetVal) pSetVal(CFSTR("f40k1"), CFSTR("changed"), appS, user, host, NULL);
    printval("set-nullcont-normal", CFPreferencesCopyValue(CFSTR("f40k1"), appS, user, host));

    printf("has-present-null = %s\n", (pHas && pHas(CFSTR("f40k1"), appS, NULL)) ? "true" : "false");
    printf("has-present-cont = %s\n", (pHas && pHas(CFSTR("f40k1"), appS, contS)) ? "true" : "false");
    printf("has-missing-null = %s\n", (pHas && pHas(CFSTR("f40nope"), appS, NULL)) ? "true" : "false");
    CFPreferencesSetValue(CFSTR("f40k1"), NULL, appS, user, host);
    CFPreferencesSynchronize(appS, user, host);
    printf("has-after-remove = %s\n", (pHas && pHas(CFSTR("f40k1"), appS, NULL)) ? "true" : "false");

    int n0 = 0, n1 = 1; double d15 = 1.5;
    CFNumberRef num0 = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &n0);
    CFNumberRef num1 = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &n1);
    CFNumberRef num15 = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &d15);
    boolcase("true-bool", kCFBooleanTrue);
    boolcase("num0", num0);
    boolcase("num1", num1);
    boolcase("numdouble", num15);
    boolcase("str1", CFSTR("1"));
    boolcase("strjunk", CFSTR("junk"));
    boolcase("null", NULL);
    CFRelease(num0); CFRelease(num1); CFRelease(num15);

    CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("v1"), appS, user, host);
    CFPreferencesSynchronize(appS, user, host);
    printval("nocache-v1", pNoCache ? pNoCache(CFSTR("f40k1"), appS, user, host) : NULL);
    CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("v2"), appS, user, host);
    printval("nocache-pending", pNoCache ? pNoCache(CFSTR("f40k1"), appS, user, host) : NULL);
    CFPreferencesSynchronize(appS, user, host);
    CFPreferencesSetValue(CFSTR("f40k1"), NULL, appS, user, host);
    CFPreferencesSynchronize(appS, user, host);
    printval("nocache-after-remove", pNoCache ? pNoCache(CFSTR("f40k1"), appS, user, host) : NULL);

    printval("copy-cont-missing", pCopyVal ? pCopyVal(CFSTR("f40nope"), appS, user, host, contS) : NULL);
    Boolean validM = true;
    Boolean bm = pGetBool ? pGetBool(CFSTR("f40nope"), appS, contS, &validM) : false;
    printf("bool-cont-missing = %s valid=%s\n", bm ? "true" : "false", validM ? "true" : "false");
    validM = true;
    CFIndex ivm = pGetInt ? pGetInt(CFSTR("f40nope"), appS, contS, &validM) : -999;
    printf("int-cont-missing = %ld valid=%s\n", (long)ivm, validM ? "true" : "false");

    CFPreferencesSetValue(CFSTR("f40k1"), CFSTR("v1"), appS, user, host);
    CFPreferencesSynchronize(appS, user, host);
    CFPreferencesSetValue(CFSTR("f40k1"), NULL, appS, user, host);
    CFPreferencesSynchronize(appS, user, host);

    printf("PROBE-DONE\n");
    return 0;
}
