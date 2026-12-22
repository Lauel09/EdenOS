#import <Foundation/Foundation.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/wait.h>

extern void *CFAllocatorAllocateTyped(CFAllocatorRef, CFIndex, unsigned long long, CFOptionFlags);
extern void *CFAllocatorReallocateTyped(CFAllocatorRef, void *, CFIndex, unsigned long long, CFOptionFlags);
extern void *CFAllocatorAllocateBytes(CFAllocatorRef, CFIndex, CFOptionFlags);
extern void *CFAllocatorReallocateBytes(CFAllocatorRef, void *, CFIndex, CFOptionFlags);
extern Boolean CFPreferencesAppValueIsForced(CFStringRef, CFStringRef);
extern void CFLog(int32_t lev, CFStringRef format, ...);
#ifndef __COREFOUNDATION_CFFILESECURITY__
typedef struct __CFFileSecurity *CFFileSecurityRef;
typedef CF_OPTIONS(CFOptionFlags, CFFileSecurityClearOptions) {
    kCFFileSecurityClearOwner = 1UL << 0,
    kCFFileSecurityClearGroup = 1UL << 1,
    kCFFileSecurityClearMode  = 1UL << 2
};
extern CFTypeID CFFileSecurityGetTypeID(void);
extern CFFileSecurityRef CFFileSecurityCreate(CFAllocatorRef);
extern CFFileSecurityRef CFFileSecurityCreateCopy(CFAllocatorRef, CFFileSecurityRef);
extern Boolean CFFileSecurityGetOwner(CFFileSecurityRef, uid_t *);
extern Boolean CFFileSecuritySetOwner(CFFileSecurityRef, uid_t);
extern Boolean CFFileSecurityGetGroup(CFFileSecurityRef, gid_t *);
extern Boolean CFFileSecuritySetGroup(CFFileSecurityRef, gid_t);
extern Boolean CFFileSecurityGetMode(CFFileSecurityRef, mode_t *);
extern Boolean CFFileSecuritySetMode(CFFileSecurityRef, mode_t);
extern Boolean CFFileSecurityClearProperties(CFFileSecurityRef, CFFileSecurityClearOptions);
#endif

#include <dlfcn.h>
#include <signal.h>

static const char *volatile gStage = "init";
static void f15Alarm(int sig) {
    (void)sig;
    char b[160];
    int n = snprintf(b, sizeof b, "HANG stage=%s\n", gStage);
    if (n > 0 && write(1, b, (size_t)n) < 0) {}
    _exit(9);
}

typedef Boolean (*IsFn)(id);
static IsFn pStr,pArr,pDict,pData,pDate,pNum,pSet,pOSet,pUrl,pVal,pTZ,pAttr,pObj,pCStr,pIdx;
static Boolean (*pMZ)(void);
static void (*pLogTest)(void);
static uid_t (*pEUID)(void);
static void resolvePriv(void){
    pStr=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSString"); pArr=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSArray");
    pDict=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSDictionary"); pData=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSData");
    pDate=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSDate"); pNum=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSNumber");
    pSet=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSSet"); pOSet=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSOrderedSet");
    pUrl=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSURL"); pVal=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSValue");
    pTZ=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSTimeZone"); pAttr=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSAttributedString");
    pObj=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSObject"); pCStr=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSCFConstantString");
    pIdx=(IsFn)dlsym(RTLD_DEFAULT,"_NSIsNSIndexSet");
    pMZ=(Boolean(*)(void))dlsym(RTLD_DEFAULT,"_CFMZEnabled");
    pLogTest=(void(*)(void))dlsym(RTLD_DEFAULT,"CFLogTest");
    pEUID=(uid_t(*)(void))dlsym(RTLD_DEFAULT,"_CFGetEUID");
}

static void showstr(const char *label, CFStringRef s) {
    char b[256] = "";
    if (s && CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8))
        printf("%s=%s\n", label, b);
    else
        printf("%s=<null>\n", label);
}

static void matrix(const char *name, id o) {
    printf("IS %-28s str=%d arr=%d dict=%d data=%d date=%d num=%d set=%d oset=%d url=%d val=%d tz=%d attr=%d obj=%d cstr=%d idxset=%d\n",
           name,
           pStr(o) ? 1 : 0, pArr(o) ? 1 : 0,
           pDict(o) ? 1 : 0, pData(o) ? 1 : 0,
           pDate(o) ? 1 : 0, pNum(o) ? 1 : 0,
           pSet(o) ? 1 : 0, pOSet(o) ? 1 : 0,
           pUrl(o) ? 1 : 0, pVal(o) ? 1 : 0,
           pTZ(o) ? 1 : 0, pAttr(o) ? 1 : 0,
           pObj(o) ? 1 : 0, pCStr(o) ? 1 : 0,
           pIdx(o) ? 1 : 0);
}

static void prop(CFURLRef url, const char *tag, CFStringRef key) {
    CFTypeRef val = NULL; CFErrorRef err = NULL;
    Boolean ok = CFURLCopyResourcePropertyForKey(url, key, (void *)&val, &err);
    char kb[128] = "";
    CFStringGetCString(key, kb, sizeof kb, kCFStringEncodingUTF8);
    printf("PROP %s %s ok=%d ", tag, kb, ok ? 1 : 0);
    if (!ok) { printf("err=%s\n", err ? "yes" : "null"); if (err) CFRelease(err); return; }
    if (!val) { printf("value=NULL\n"); return; }
    CFTypeID t = CFGetTypeID(val);
    if (t == CFStringGetTypeID()) { char b[256] = ""; CFStringGetCString((CFStringRef)val, b, sizeof b, kCFStringEncodingUTF8); printf("str=%s\n", b); }
    else if (t == CFNumberGetTypeID()) { long long v = 0; CFNumberGetValue((CFNumberRef)val, kCFNumberLongLongType, &v); printf("num=%lld\n", v); }
    else if (t == CFBooleanGetTypeID()) printf("bool=%d\n", CFBooleanGetValue((CFBooleanRef)val) ? 1 : 0);
    else if (t == CFDateGetTypeID()) printf("date=yes\n");
    else if (t == CFDataGetTypeID()) printf("data len=%ld\n", (long)CFDataGetLength((CFDataRef)val));
    else printf("othertype=%lu\n", (unsigned long)t);
    CFRelease(val);
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGALRM, f15Alarm);
    alarm(90);
    printf("BEGIN f15-cf probe\n");

    resolvePriv();
    printf("MZENABLED=%s\n", pMZ ? (pMZ() ? "1" : "0") : "unavailable");
    printf("EUID match=%s\n", pEUID ? (pEUID() == geteuid() ? "1" : "0") : "unavailable");
    /* host CFLogTest() segfaults when called outside CF's test harness (out/F15/logtest2), so pin presence only */
    printf("LOGTEST %s\n", pLogTest ? "found" : "missing");

    /* typed allocator */
    unsigned char *p = (unsigned char *)CFAllocatorAllocateTyped(kCFAllocatorDefault, 64, 0, 0);
    printf("ALLOC-TYPED %s\n", p ? "nonnull" : "null");
    if (p) { memset(p, 0xAB, 64); unsigned char *q = (unsigned char *)CFAllocatorReallocateTyped(kCFAllocatorDefault, p, 128, 0, 0);
        printf("REALLOC-TYPED %s preserve=%d\n", q ? "nonnull" : "null", (q && q[0] == 0xAB && q[63] == 0xAB) ? 1 : 0);
        if (q) CFAllocatorDeallocate(kCFAllocatorDefault, q); }
    unsigned char *r = (unsigned char *)CFAllocatorAllocateBytes(kCFAllocatorDefault, 32, 0);
    printf("ALLOC-BYTES %s\n", r ? "nonnull" : "null");
    if (r) { memset(r, 0xCD, 32); unsigned char *s2 = (unsigned char *)CFAllocatorReallocateBytes(kCFAllocatorDefault, r, 48, 0);
        printf("REALLOC-BYTES %s preserve=%d\n", s2 ? "nonnull" : "null", (s2 && s2[0] == 0xCD) ? 1 : 0);
        if (s2) CFAllocatorDeallocate(kCFAllocatorDefault, s2); }

    /* forced prefs */
    CFStringRef key = CFSTR("F15ProbeKey"), app = CFSTR("com.example.f15");
    printf("FORCED before=%d\n", CFPreferencesAppValueIsForced(key, app) ? 1 : 0);
    printf("FORCED current=%d\n", CFPreferencesAppValueIsForced(key, kCFPreferencesCurrentApplication) ? 1 : 0);

    /* url keys subset (values) */
    showstr("KEY FileSize", kCFURLFileSizeKey);
    showstr("KEY IsRegularFile", kCFURLIsRegularFileKey);
    showstr("KEY IsSymbolicLink", kCFURLIsSymbolicLinkKey);
    showstr("KEY LocalizedName", kCFURLLocalizedNameKey);
    showstr("KEY Name", kCFURLNameKey);
    showstr("KEY Path", kCFURLPathKey);
    showstr("KEY TypeIdentifier", kCFURLTypeIdentifierKey);
    showstr("KEY ContentModDate", kCFURLContentModificationDateKey);
    showstr("KEY IsDirectory", kCFURLIsDirectoryKey);

    /* CFURL resource properties on a real file + dir */
    const char *fpath = "/tmp/f15probe-file.txt";
    const char *dpath = "/tmp/f15probe-dir";
    FILE *f = fopen(fpath, "w"); if (f) { fputs("hello-f15\n", f); fclose(f); }
    mkdir(dpath, 0755);
    CFURLRef furl = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)fpath, (CFIndex)strlen(fpath), false);
    CFURLRef durl = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)dpath, (CFIndex)strlen(dpath), true);
    CFStringRef keys[] = {kCFURLIsDirectoryKey, kCFURLIsRegularFileKey, kCFURLIsSymbolicLinkKey, kCFURLFileSizeKey, kCFURLNameKey, kCFURLLocalizedNameKey, kCFURLTypeIdentifierKey, kCFURLPathKey, kCFURLContentModificationDateKey, kCFURLCreationDateKey, kCFURLIsExecutableKey, kCFURLIsReadableKey, kCFURLIsWritableKey, kCFURLFileAllocatedSizeKey, kCFURLTotalFileSizeKey};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        prop(furl, "FILE", keys[i]);
        prop(durl, "DIR", keys[i]);
    }
    {
        CFFileSecurityRef fs = NULL; CFErrorRef ferr = NULL;
        Boolean fok = CFURLCopyResourcePropertyForKey(furl, kCFURLFileSecurityKey, &fs, &ferr);
        mode_t fm = 0; uid_t fu = 0; gid_t fg = 0;
        printf("FILESEC URL ok=%d nonnull=%d hasMode=%d mode=0%o hasOwner=%d hasGroup=%d\n",
               fok ? 1 : 0, fs != NULL,
               (fs && CFFileSecurityGetMode(fs, &fm)) ? 1 : 0, (unsigned)fm,
               (fs && CFFileSecurityGetOwner(fs, &fu)) ? 1 : 0,
               (fs && CFFileSecurityGetGroup(fs, &fg)) ? 1 : 0);
        if (fs) CFRelease(fs);
        CFFileSecurityRef nfs = CFFileSecurityCreate(kCFAllocatorDefault);
        mode_t m2 = 0; uid_t u2 = 0;
        printf("FILESEC NEW getMode=%d\n", CFFileSecurityGetMode(nfs, &m2) ? 1 : 0);
        CFFileSecuritySetMode(nfs, 0640);
        CFFileSecuritySetOwner(nfs, 100);
        printf("FILESEC SET getMode=%d mode=0%o getOwner=%d owner=%u\n",
               CFFileSecurityGetMode(nfs, &m2) ? 1 : 0, (unsigned)m2,
               CFFileSecurityGetOwner(nfs, &u2) ? 1 : 0, (unsigned)u2);
        CFFileSecurityRef cfs = CFFileSecurityCreateCopy(kCFAllocatorDefault, nfs);
        CFFileSecurityClearProperties(cfs, kCFFileSecurityClearMode);
        printf("FILESEC COPYCLEAR getMode=%d getOwner=%d\n",
               CFFileSecurityGetMode(cfs, &m2) ? 1 : 0,
               CFFileSecurityGetOwner(cfs, &u2) ? 1 : 0);
        CFRelease(cfs); CFRelease(nfs);
    }
    CFRelease(furl); CFRelease(durl);
    unlink(fpath); rmdir(dpath);

    {
        typedef CFDictionaryRef (*VerFn)(void);
        VerFn sup = (VerFn)dlsym(RTLD_DEFAULT, "_CFCopySupplementalVersionDictionary");
        CFDictionaryRef vd = sup ? sup() : NULL;
        CFStringRef pv = vd ? (CFStringRef)CFDictionaryGetValue(vd, CFSTR("ProductVersion")) : NULL;
        printf("SUPVER nonnull=%d hasPV=%d\n", vd != NULL, pv && CFGetTypeID(pv) == CFStringGetTypeID());
        if (vd) CFRelease(vd);

        gStage = "readdir";
        DIR *dp = opendir("/System/Library/Frameworks/CoreFoundation.framework");
        int dentries = 0;
        struct dirent *de = NULL;
        while (dp && (de = readdir(dp)) != NULL && dentries < 10000) dentries++;
        if (dp) closedir(dp);
        printf("READDIR ok=%d entries_positive=%d\n", dp != NULL, dentries > 0);
        gStage = "parse-empty";
        CFDataRef ed = CFDataCreate(kCFAllocatorDefault, NULL, 0);
        CFPropertyListRef ep = CFPropertyListCreateWithData(kCFAllocatorDefault, ed, 0, NULL, NULL);
        printf("EMPTYPLIST nonnull=%d\n", ep != NULL);
        if (ep) CFRelease(ep);
        CFRelease(ed);
        gStage = "cf-log";
        pid_t lp = fork();
        if (lp == 0) {
            alarm(60);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) { dup2(dn, 2); close(dn); }
            CFLog(3, CFSTR("f15 probe log"));
            _exit(0);
        }
        int lst = 0;
        if (lp > 0) waitpid(lp, &lst, 0);
        printf("CFLOG exit=%d\n", (lp > 0 && WIFEXITED(lst)) ? WEXITSTATUS(lst) : -1);
        gStage = "read-plist";
        CFURLRef pu = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/System/Library/Frameworks/CoreFoundation.framework/Resources/Info.plist"), kCFURLPOSIXPathStyle, false);
        CFDataRef pd = NULL;
        CFURLCreateDataAndPropertiesFromResource(kCFAllocatorDefault, pu, &pd, NULL, NULL, NULL);
        printf("PLISTDATA nonnull=%d\n", pd != NULL);
        if (pd) CFRelease(pd);
        CFRelease(pu);
        gStage = "infodict";
        CFURLRef iu = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/System/Library/Frameworks/CoreFoundation.framework"), kCFURLPOSIXPathStyle, true);
        CFDictionaryRef idict = CFBundleCopyInfoDictionaryInDirectory(iu);
        printf("INFODICT nonnull=%d\n", idict != NULL);
        if (idict) CFRelease(idict);
        CFRelease(iu);

        typedef CFBundleRef (*BUniqFn)(CFAllocatorRef, CFURLRef);
        BUniqFn bu = (BUniqFn)dlsym(RTLD_DEFAULT, "_CFBundleCreateUnique");
        CFURLRef bUrl = CFURLCreateWithFileSystemPath(kCFAllocatorDefault, CFSTR("/System/Library/Frameworks/CoreFoundation.framework"), kCFURLPOSIXPathStyle, true);
        gStage = "bundle-create";
        CFBundleRef b1 = CFBundleCreate(kCFAllocatorDefault, bUrl);
        gStage = "bundle-unique1";
        CFBundleRef b2 = bu ? bu(kCFAllocatorDefault, bUrl) : NULL;
        gStage = "bundle-unique2";
        CFBundleRef b3 = bu ? bu(kCFAllocatorDefault, bUrl) : NULL;
        printf("BUNIQUE b1=%d b2=%d b3=%d uniq12=%d uniq23=%d\n",
               b1 != NULL, b2 != NULL, b3 != NULL, b1 && b2 && b1 != b2, b2 && b3 && b2 != b3);
        gStage = "bundle-release";
        if (b3) CFRelease(b3);
        if (b2) CFRelease(b2);
        if (b1) CFRelease(b1);
        CFRelease(bUrl);

        CFStringRef *tk = (CFStringRef *)dlsym(RTLD_DEFAULT, "NSURLThumbnailDictionaryKey");
        showstr("KEY Thumbnail", tk ? *tk : NULL);

        typedef CFPropertyListRef (*CAppFn)(CFStringRef, CFStringRef, CFStringRef);
        typedef void (*SAppFn)(CFStringRef, CFPropertyListRef, CFStringRef, CFStringRef);
        typedef Boolean (*SyncFn)(CFStringRef, CFStringRef, CFStringRef, CFStringRef);
        typedef Boolean (*BAppFn)(CFStringRef, CFStringRef, CFStringRef, Boolean *);
        CAppFn capp = (CAppFn)dlsym(RTLD_DEFAULT, "_CFPreferencesCopyAppValueWithContainer");
        SAppFn sapp = (SAppFn)dlsym(RTLD_DEFAULT, "_CFPreferencesSetAppValueWithContainer");
        SyncFn csync = (SyncFn)dlsym(RTLD_DEFAULT, "_CFPreferencesSynchronizeWithContainer");
        BAppFn cbool = (BAppFn)dlsym(RTLD_DEFAULT, "_CFPreferencesGetAppBooleanValueWithContainer");
        if (capp && sapp && csync && cbool) {
            const char *cdir = "/tmp/f15probe-cont";
            mkdir(cdir, 0755);
            mkdir("/tmp/f15probe-cont/Library", 0755);
            mkdir("/tmp/f15probe-cont/Library/Preferences", 0755);
            CFStringRef cs = CFStringCreateWithCString(kCFAllocatorDefault, cdir, kCFStringEncodingUTF8);
            CFStringRef cappID = CFSTR("com.example.f15cont");
            sapp(CFSTR("Flag"), kCFBooleanTrue, cappID, cs);
            Boolean sy = csync(cappID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost, cs);
            Boolean valid = false;
            Boolean bv = cbool(CFSTR("Flag"), cappID, cs, &valid);
            CFPropertyListRef cv = capp(CFSTR("Flag"), cappID, cs);
            printf("PREFCONT sync=%d bool=%d valid=%d match=%d\n", sy ? 1 : 0, bv ? 1 : 0, valid ? 1 : 0, cv == kCFBooleanTrue);
            if (cv) CFRelease(cv);
            sapp(CFSTR("Flag"), NULL, cappID, cs);
            csync(cappID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost, cs);
            CFRelease(cs);
            unlink("/tmp/f15probe-cont/Library/Preferences/com.example.f15cont.plist");
            rmdir("/tmp/f15probe-cont/Library/Preferences");
            rmdir("/tmp/f15probe-cont/Library");
            rmdir(cdir);
        } else {
            printf("PREFCONT unavailable\n");
        }
    }

    {
        typedef CFStringRef (*NumFn)(CFStringRef);
        NumFn numFn = (NumFn)dlsym(RTLD_DEFAULT, "_CFLocaleCopyNumberingSystemForLocaleIdentifier");
        if (!numFn) {
            printf("NUMSYS unavailable\n");
        } else {
            const char *locs[] = {"en_US", "ar_EG", "fa_IR", "de_DE", "bogus_LOCALE_XYZ"};
            for (unsigned i = 0; i < sizeof locs / sizeof locs[0]; i++) {
                CFStringRef id = CFStringCreateWithCString(kCFAllocatorDefault, locs[i], kCFStringEncodingUTF8);
                CFStringRef r = numFn(id);
                char b[128] = "<null>";
                if (r) CFStringGetCString(r, b, sizeof b, kCFStringEncodingUTF8);
                printf("NUMSYS %s=%s\n", locs[i], b);
                if (r) CFRelease(r);
                CFRelease(id);
            }
            CFStringRef rn = numFn(NULL);
            printf("NUMSYS NULL=%s\n", rn ? "nonnull" : "null");
            if (rn) CFRelease(rn);
        }
    }
    if (!pStr) { printf("NSIS unavailable\n"); printf("END f15-cf probe\n"); return 0; }
    /* __NSIs matrix */
    matrix("CFString", (id)CFSTR("x"));
    matrix("NSStringLiteral", @"lit");
    matrix("NSStringAlloc", [[NSString alloc] initWithUTF8String:"y"]);
    matrix("NSMutableString", [NSMutableString stringWithString:@"z"]);
    matrix("CFArray", (id)CFArrayCreate(kCFAllocatorDefault, NULL, 0, NULL));
    matrix("NSArrayLiteral", @[@"a"]);
    matrix("NSMutableArray", [NSMutableArray array]);
    matrix("CFDictionary", (id)CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, NULL, NULL));
    matrix("NSDictionaryLiteral", @{@"k": @"v"});
    matrix("CFNumber", (id)CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &(int){42}));
    matrix("NSNumberLiteral", @42);
    matrix("NSValue", [NSValue valueWithPointer:(void *)0x1234]);
    matrix("NSDateNow", [NSDate date]);
    matrix("NSNull", [NSNull null]);
    matrix("CFData", (id)CFDataCreate(kCFAllocatorDefault, (const UInt8 *)"ab", 2));
    matrix("NSData", [NSData dataWithBytes:"ab" length:2]);
    matrix("NSSet", [NSSet setWithObject:@"a"]);
    matrix("NSMutableSet", [NSMutableSet set]);
    matrix("NSOrderedSet", [NSOrderedSet orderedSetWithObject:@"a"]);
    matrix("NSMutableOrderedSet", [NSMutableOrderedSet orderedSet]);
    matrix("NSURL", [NSURL URLWithString:@"https://example.com/"]);
    matrix("NSTimeZone", [NSTimeZone timeZoneForSecondsFromGMT:0]);
    matrix("NSAttributedString", [[NSAttributedString alloc] initWithString:@"a"]);
    matrix("NSIndexSet", [NSIndexSet indexSetWithIndex:3]);
    matrix("NSCache", [[NSCache alloc] init]);
    matrix("NSObject", [[NSObject alloc] init]);
    printf("END f15-cf probe\n");
    return 0;
}
