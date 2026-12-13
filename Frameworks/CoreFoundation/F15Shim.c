// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <objc/runtime.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <pwd.h>
#include <sys/stat.h>
#include <limits.h>

extern void CFLog(int32_t lev, CFStringRef format, ...);
extern int __CFConstantStringClassReference[];
extern const CFStringRef kCFURLIsExecutableKey, kCFURLIsReadableKey, kCFURLIsWritableKey;
extern const CFStringRef kCFURLFileAllocatedSizeKey, kCFURLTotalFileSizeKey, kCFURLCanonicalPathKey;
extern const CFStringRef kCFURLContentAccessDateKey, kCFURLAttributeModificationDateKey;
extern const CFStringRef kCFBundleIdentifierKey;
extern void CFURLClearResourcePropertyCache(CFURLRef url);
extern void CFURLClearResourcePropertyCacheForKey(CFURLRef url, CFStringRef key);

static Boolean chainIs(id o, const char *clsName) {
    if (!o || !clsName) return false;
    Class want = objc_getClass(clsName);
    if (!want) return false;
    Class c = object_getClass(o);
    while (c) {
        if (c == want) return true;
        c = class_getSuperclass(c);
    }
    return false;
}

Boolean __NSIsNSString(id o) { return chainIs(o, "NSString"); }
Boolean __NSIsNSArray(id o) { return chainIs(o, "NSArray"); }
Boolean __NSIsNSDictionary(id o) { return chainIs(o, "NSDictionary"); }
Boolean __NSIsNSData(id o) { return chainIs(o, "NSData"); }
Boolean __NSIsNSDate(id o) { return chainIs(o, "NSDate"); }
Boolean __NSIsNSNumber(id o) { return chainIs(o, "NSNumber"); }
Boolean __NSIsNSSet(id o) { return chainIs(o, "NSSet"); }
Boolean __NSIsNSOrderedSet(id o) { return chainIs(o, "NSOrderedSet"); }
Boolean __NSIsNSURL(id o) { return chainIs(o, "NSURL"); }
Boolean __NSIsNSValue(id o) { return chainIs(o, "NSValue"); }
Boolean __NSIsNSTimeZone(id o) { return chainIs(o, "NSTimeZone"); }
Boolean __NSIsNSAttributedString(id o) { return chainIs(o, "NSAttributedString"); }
Boolean __NSIsNSObject(id o) { return o != NULL; }
Boolean __NSIsNSIndexSet(id o) { return chainIs(o, "NSIndexSet"); }

Boolean __NSIsNSCFConstantString(id o) {
    if (!o) return false;
    Class c = object_getClass(o);
    if (c == (Class)&__CFConstantStringClassReference) return true;
    while (c) {
        const char *n = class_getName(c);
        if (n && (strcmp(n, "NSConstantString") == 0 || strcmp(n, "NSCFConstantString") == 0)) return true;
        c = class_getSuperclass(c);
    }
    return false;
}

Boolean __CFMZEnabled(void) {
    return false;
}

uid_t __CFGetEUID(void) {
    return geteuid();
}

extern int32_t uloc_getKeywordValue(const char *localeID, const char *keywordName, char *result, int32_t resultCapacity, void *status);

CFStringRef __CFLocaleCopyNumberingSystemForLocaleIdentifier(CFStringRef localeID) {
    char loc[128] = "";
    if (localeID) CFStringGetCString(localeID, loc, sizeof loc, kCFStringEncodingUTF8);
    char kw[64] = "";
    int status = 0;
    int32_t len = uloc_getKeywordValue(loc[0] ? loc : "en_US", "numbers", kw, (int32_t)sizeof kw, &status);
    if (status == 0 && len > 0 && kw[0])
        return CFStringCreateWithCString(kCFAllocatorDefault, kw, kCFStringEncodingUTF8);
    return CFStringCreateWithCString(kCFAllocatorDefault, "latn", kCFStringEncodingUTF8);
}

void _CFLogTest(void) {
    CFLog(3, CFSTR("CFLogTest"));
}

static Boolean keyIs(CFStringRef key, CFStringRef known) {
    return key && known && CFStringCompare(key, known, 0) == kCFCompareEqualTo;
}

static CFTypeRef boolVal(Boolean v) {
    return v ? (CFTypeRef)kCFBooleanTrue : (CFTypeRef)kCFBooleanFalse;
}

static CFTypeRef numVal(long long v) {
    return (CFTypeRef)CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
}

static CFTypeRef dateVal(time_t t) {
    return (CFTypeRef)CFDateCreate(kCFAllocatorDefault, (CFAbsoluteTime)t - 978307200.0);
}

static const char *f15UTIForPath(const char *path, Boolean isDir) {
    if (isDir) return "public.folder";
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    const char *ext = (dot && (!slash || dot > slash)) ? dot + 1 : "";
    if (!strcmp(ext, "txt") || !strcmp(ext, "md") || !strcmp(ext, "c") || !strcmp(ext, "h") || !strcmp(ext, "m")) return "public.plain-text";
    if (!strcmp(ext, "png")) return "public.png";
    if (!strcmp(ext, "jpg") || !strcmp(ext, "jpeg")) return "public.jpeg";
    if (!strcmp(ext, "html") || !strcmp(ext, "htm")) return "public.html";
    if (!strcmp(ext, "json")) return "public.json";
    if (!strcmp(ext, "pdf")) return "public.pdf";
    return "public.data";
}

Boolean CFURLCopyResourcePropertyForKey(CFURLRef url, CFStringRef key, void *propertyValueTypeRefPtr, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!url || !key || !propertyValueTypeRefPtr) return false;
    CFStringRef pathStr = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    if (!pathStr) return false;
    char path[PATH_MAX] = "";
    Boolean havePath = CFStringGetCString(pathStr, path, sizeof path, kCFStringEncodingUTF8);
    CFRelease(pathStr);
    if (!havePath) return false;
    struct stat lst;
    if (lstat(path, &lst) != 0) return false;
    Boolean isLnk = S_ISLNK(lst.st_mode);
    struct stat st = lst;
    if (isLnk) {
        struct stat tst;
        if (stat(path, &tst) == 0) st = tst;
    }
    Boolean isDir = S_ISDIR(st.st_mode);
    CFTypeRef val = NULL;
    if (keyIs(key, kCFURLIsDirectoryKey)) {
        val = boolVal(isDir);
    } else if (keyIs(key, kCFURLIsRegularFileKey)) {
        val = boolVal(S_ISREG(st.st_mode));
    } else if (keyIs(key, kCFURLIsSymbolicLinkKey)) {
        val = boolVal(isLnk);
    } else if (keyIs(key, kCFURLIsExecutableKey)) {
        val = boolVal((st.st_mode & 0111) != 0);
    } else if (keyIs(key, kCFURLIsReadableKey)) {
        val = boolVal(access(path, R_OK) == 0);
    } else if (keyIs(key, kCFURLIsWritableKey)) {
        val = boolVal(access(path, W_OK) == 0);
    } else if (keyIs(key, kCFURLFileSizeKey) || keyIs(key, kCFURLTotalFileSizeKey)) {
        if (S_ISREG(st.st_mode)) val = numVal((long long)st.st_size);
    } else if (keyIs(key, kCFURLFileAllocatedSizeKey)) {
        if (S_ISREG(st.st_mode)) val = numVal((long long)st.st_blocks * 512);
    } else if (keyIs(key, kCFURLNameKey) || keyIs(key, kCFURLLocalizedNameKey)) {
        const char *slash = strrchr(path, '/');
        const char *base = slash ? slash + 1 : path;
        if (*base) val = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, base, kCFStringEncodingUTF8);
    } else if (keyIs(key, kCFURLPathKey)) {
        val = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
    } else if (keyIs(key, kCFURLCanonicalPathKey)) {
        char rp[PATH_MAX];
        if (realpath(path, rp)) val = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, rp, kCFStringEncodingUTF8);
    } else if (keyIs(key, kCFURLTypeIdentifierKey)) {
        val = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, f15UTIForPath(path, isDir), kCFStringEncodingUTF8);
    } else if (keyIs(key, kCFURLContentModificationDateKey)) {
        val = dateVal(st.st_mtime);
    } else if (keyIs(key, kCFURLCreationDateKey)) {
        time_t bt = st.st_birthtimespec.tv_sec;
        val = dateVal(bt > 0 ? bt : st.st_ctime);
    } else if (keyIs(key, kCFURLContentAccessDateKey)) {
        val = dateVal(st.st_atime);
    } else if (keyIs(key, kCFURLAttributeModificationDateKey)) {
        val = dateVal(st.st_ctime);
    }
    *(CFTypeRef *)propertyValueTypeRefPtr = val;
    return true;
}

CFDictionaryRef CFURLCopyResourcePropertiesForKeys(CFURLRef url, CFArrayRef keys, CFErrorRef *error) {
    if (error) *error = NULL;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    CFIndex n = keys ? CFArrayGetCount(keys) : 0;
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef key = (CFStringRef)CFArrayGetValueAtIndex(keys, i);
        CFTypeRef val = NULL;
        if (CFURLCopyResourcePropertyForKey(url, key, &val, NULL) && val) {
            CFDictionarySetValue(dict, key, val);
            CFRelease(val);
        }
    }
    return (CFDictionaryRef)dict;
}

void CFURLClearResourcePropertyCache(CFURLRef url) {
    (void)url;
}

void CFURLClearResourcePropertyCacheForKey(CFURLRef url, CFStringRef key) {
    (void)url;
    (void)key;
}

Boolean CFPreferencesAppValueIsForced(CFStringRef key, CFStringRef applicationID) {
    if (!key || !applicationID) return false;
    CFStringRef appID = applicationID;
    CFStringRef ownedID = NULL;
    if (appID == kCFPreferencesCurrentApplication) {
        CFBundleRef mainBundle = CFBundleGetMainBundle();
        if (mainBundle) {
            CFTypeRef bid = CFBundleGetValueForInfoDictionaryKey(mainBundle, kCFBundleIdentifierKey);
            if (bid && CFGetTypeID(bid) == CFStringGetTypeID()) ownedID = (CFStringRef)CFRetain(bid);
        }
        if (!ownedID) return false;
        appID = ownedID;
    }
    char appBuf[256] = "";
    Boolean ok = CFStringGetCString(appID, appBuf, sizeof appBuf, kCFStringEncodingUTF8);
    if (ownedID) CFRelease(ownedID);
    if (!ok || !appBuf[0]) return false;
    const char *user = NULL;
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_name) user = pw->pw_name;
    if (!user) user = getenv("USER");
    if (!user) user = "";
    char paths[2][PATH_MAX];
    if (user[0])
        snprintf(paths[0], sizeof paths[0], "/Library/Managed Preferences/%s/%s.plist", user, appBuf);
    else
        paths[0][0] = '\0';
    snprintf(paths[1], sizeof paths[1], "/Library/Managed Preferences/%s.plist", appBuf);
    for (int i = 0; i < 2; i++) {
        if (!paths[i][0]) continue;
        CFURLRef furl = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)paths[i], (CFIndex)strlen(paths[i]), false);
        if (!furl) continue;
        CFReadStreamRef stream = CFReadStreamCreateWithFile(kCFAllocatorDefault, furl);
        CFRelease(furl);
        if (!stream) continue;
        if (!CFReadStreamOpen(stream)) { CFRelease(stream); continue; }
        CFPropertyListRef plist = CFPropertyListCreateFromStream(kCFAllocatorDefault, stream, 0, kCFPropertyListImmutable, NULL, NULL);
        CFReadStreamClose(stream);
        CFRelease(stream);
        if (!plist) continue;
        Boolean forced = false;
        if (CFGetTypeID(plist) == CFDictionaryGetTypeID())
            forced = CFDictionaryContainsKey((CFDictionaryRef)plist, key);
        CFRelease(plist);
        if (forced) return true;
    }
    return false;
}
