#import <Foundation/Foundation.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern void *CFAllocatorAllocateTyped(CFAllocatorRef, CFIndex, unsigned long long, CFOptionFlags);
extern void *CFAllocatorReallocateTyped(CFAllocatorRef, void *, CFIndex, unsigned long long, CFOptionFlags);
extern void *CFAllocatorAllocateBytes(CFAllocatorRef, CFIndex, CFOptionFlags);
extern void *CFAllocatorReallocateBytes(CFAllocatorRef, void *, CFIndex, CFOptionFlags);
extern Boolean CFPreferencesAppValueIsForced(CFStringRef, CFStringRef);

#include <dlfcn.h>
typedef Boolean (*IsFn)(id);
static IsFn pStr,pArr,pDict,pData,pDate,pNum,pSet,pOSet,pUrl,pVal,pTZ,pAttr,pObj,pCStr,pIdx;
static Boolean (*pMZ)(void);
static void (*pLogTest)(void);
static uid_t (*pEUID)(void);
static void resolvePriv(void){
    pStr=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSString"); pArr=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSArray");
    pDict=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSDictionary"); pData=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSData");
    pDate=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSDate"); pNum=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSNumber");
    pSet=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSSet"); pOSet=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSOrderedSet");
    pUrl=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSURL"); pVal=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSValue");
    pTZ=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSTimeZone"); pAttr=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSAttributedString");
    pObj=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSObject"); pCStr=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSCFConstantString");
    pIdx=(IsFn)dlsym(RTLD_DEFAULT,"__NSIsNSIndexSet");
    pMZ=(Boolean(*)(void))dlsym(RTLD_DEFAULT,"__CFMZEnabled");
    pLogTest=(void(*)(void))dlsym(RTLD_DEFAULT,"_CFLogTest");
    pEUID=(uid_t(*)(void))dlsym(RTLD_DEFAULT,"__CFGetEUID");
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
    printf("BEGIN f15-cf probe\n");

    resolvePriv();
    printf("MZENABLED=%s\n", pMZ ? (pMZ() ? "1" : "0") : "unavailable");
    printf("EUID match=%s\n", pEUID ? (pEUID() == geteuid() ? "1" : "0") : "unavailable");
    if (pLogTest) { printf("LOGTEST-BEGIN\n"); pLogTest(); printf("LOGTEST-END\n"); } else printf("LOGTEST unavailable\n");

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
    CFRelease(furl); CFRelease(durl);
    unlink(fpath); rmdir(dpath);

    {
        typedef CFStringRef (*NumFn)(CFStringRef);
        NumFn numFn = (NumFn)dlsym(RTLD_DEFAULT, "__CFLocaleCopyNumberingSystemForLocaleIdentifier");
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
