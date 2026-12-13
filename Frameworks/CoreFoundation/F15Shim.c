// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include "CFFileSecurity.h"
#include <objc/runtime.h>
#include <pthread.h>
#include <fcntl.h>
#include <errno.h>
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
extern const CFStringRef kCFURLContentAccessDateKey, kCFURLAttributeModificationDateKey, kCFURLFileSecurityKey;
extern const CFStringRef kCFBundleIdentifierKey;
extern void CFURLClearResourcePropertyCache(CFURLRef url);
extern void CFURLClearResourcePropertyCacheForKey(CFURLRef url, CFStringRef key);
extern void CFPreferencesFlushCaches(void);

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

Boolean _NSIsNSString(id o) { return chainIs(o, "NSString"); }
Boolean _NSIsNSArray(id o) { return chainIs(o, "NSArray"); }
Boolean _NSIsNSDictionary(id o) { return chainIs(o, "NSDictionary"); }
Boolean _NSIsNSData(id o) { return chainIs(o, "NSData"); }
Boolean _NSIsNSDate(id o) { return chainIs(o, "NSDate"); }
Boolean _NSIsNSNumber(id o) { return chainIs(o, "NSNumber"); }
Boolean _NSIsNSSet(id o) { return chainIs(o, "NSSet"); }
Boolean _NSIsNSOrderedSet(id o) { return chainIs(o, "NSOrderedSet"); }
Boolean _NSIsNSURL(id o) { return chainIs(o, "NSURL"); }
Boolean _NSIsNSValue(id o) { return chainIs(o, "NSValue"); }
Boolean _NSIsNSTimeZone(id o) { return chainIs(o, "NSTimeZone"); }
Boolean _NSIsNSAttributedString(id o) { return chainIs(o, "NSAttributedString"); }
Boolean _NSIsNSObject(id o) { return o != NULL; }
Boolean _NSIsNSIndexSet(id o) { return chainIs(o, "NSIndexSet"); }

Boolean _NSIsNSCFConstantString(id o) {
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

Boolean _CFMZEnabled(void) {
    return false;
}

uid_t _CFGetEUID(void) {
    return geteuid();
}

typedef struct UNumberingSystem UNumberingSystem;
extern UNumberingSystem *unumsys_open(const char *locale, int *status);
extern const char *unumsys_getName(const UNumberingSystem *unumsys);
extern void unumsys_close(UNumberingSystem *unumsys);

CFStringRef _CFLocaleCopyNumberingSystemForLocaleIdentifier(CFStringRef localeID) {
    char loc[128] = "";
    if (localeID) CFStringGetCString(localeID, loc, sizeof loc, kCFStringEncodingUTF8);
    int status = 0;
    UNumberingSystem *ns = unumsys_open(loc[0] ? loc : "en_US", &status);
    if (ns && status <= 0) {
        const char *name = unumsys_getName(ns);
        CFStringRef out = (name && name[0]) ? CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8) : NULL;
        unumsys_close(ns);
        if (out) return out;
    } else if (ns) {
        unumsys_close(ns);
    }
    return CFStringCreateWithCString(kCFAllocatorDefault, "latn", kCFStringEncodingUTF8);
}

void CFLogTest(void) {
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
    } else if (keyIs(key, kCFURLFileSecurityKey)) {
        CFFileSecurityRef fs = CFFileSecurityCreate(kCFAllocatorDefault);
        if (fs) {
            CFFileSecuritySetOwner(fs, st.st_uid);
            CFFileSecuritySetGroup(fs, st.st_gid);
            CFFileSecuritySetMode(fs, st.st_mode);
            val = (CFTypeRef)fs;
        }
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

static pthread_mutex_t gContPrefsLock = PTHREAD_MUTEX_INITIALIZER;
static CFMutableDictionaryRef gContPrefsMap = NULL;
static Boolean gPrefInvalidPlistDelete = false;
static Boolean gPrefsSyncIsSynchronous = false;

static CFStringRef f15ResolveAppID(CFStringRef appID) {
    if (!appID) return NULL;
    if (appID == kCFPreferencesCurrentApplication || CFEqual(appID, kCFPreferencesCurrentApplication)) {
        CFBundleRef mb = CFBundleGetMainBundle();
        if (mb) {
            CFTypeRef bid = CFBundleGetValueForInfoDictionaryKey(mb, kCFBundleIdentifierKey);
            if (bid && CFGetTypeID(bid) == CFStringGetTypeID()) return (CFStringRef)CFRetain(bid);
        }
        return (CFStringRef)CFRetain(CFSTR("kCFPreferencesCurrentApplication"));
    }
    return (CFStringRef)CFRetain(appID);
}

static Boolean f15ContainerPlistPath(CFStringRef containerPath, CFStringRef appID, char *fileOut, size_t fileCap) {
    char cont[PATH_MAX] = "";
    char app[256] = "";
    if (!containerPath || !CFStringGetCString(containerPath, cont, sizeof cont, kCFStringEncodingUTF8) || !cont[0]) return false;
    CFStringRef resolved = f15ResolveAppID(appID);
    if (!resolved) return false;
    Boolean ok = CFStringGetCString(resolved, app, sizeof app, kCFStringEncodingUTF8);
    CFRelease(resolved);
    if (!ok || !app[0]) return false;
    snprintf(fileOut, fileCap, "%s/Library/Preferences/%s.plist", cont, app);
    return true;
}

static void f15EnsureParentDirs(const char *containerPath) {
    char buf[PATH_MAX];
    snprintf(buf, sizeof buf, "%s", containerPath);
    mkdir(buf, 0755);
    snprintf(buf, sizeof buf, "%s/Library", containerPath);
    mkdir(buf, 0755);
    snprintf(buf, sizeof buf, "%s/Library/Preferences", containerPath);
    mkdir(buf, 0755);
}

static CFMutableDictionaryRef f15GetContainerDictLocked(CFStringRef containerPath, CFStringRef appID, Boolean create) {
    char path[PATH_MAX];
    if (!f15ContainerPlistPath(containerPath, appID, path, sizeof path)) return NULL;
    if (!gContPrefsMap) {
        if (!create) return NULL;
        gContPrefsMap = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (!gContPrefsMap) return NULL;
    }
    CFStringRef cacheKey = CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
    if (!cacheKey) return NULL;
    CFMutableDictionaryRef dict = (CFMutableDictionaryRef)CFDictionaryGetValue(gContPrefsMap, cacheKey);
    if (!dict && create) {
        CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
        if (url) {
            CFReadStreamRef rs = CFReadStreamCreateWithFile(kCFAllocatorDefault, url);
            if (rs) {
                if (CFReadStreamOpen(rs)) {
                    CFPropertyListRef pl = CFPropertyListCreateFromStream(kCFAllocatorDefault, rs, 0, kCFPropertyListMutableContainersAndLeaves, NULL, NULL);
                    if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) dict = (CFMutableDictionaryRef)pl;
                    else if (pl) CFRelease(pl);
                    CFReadStreamClose(rs);
                }
                CFRelease(rs);
            }
            CFRelease(url);
        }
        if (!dict) dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (dict) {
            CFDictionarySetValue(gContPrefsMap, cacheKey, dict);
            CFRelease(dict);
            dict = (CFMutableDictionaryRef)CFDictionaryGetValue(gContPrefsMap, cacheKey);
        }
    }
    CFRelease(cacheKey);
    return dict;
}

CFPropertyListRef _CFPreferencesCopyValueWithContainer(CFStringRef key, CFStringRef applicationID, CFStringRef userName, CFStringRef hostName, CFStringRef containerPath) {
    if (!containerPath) return CFPreferencesCopyValue(key, applicationID, userName, hostName);
    if (!key || !applicationID) return NULL;
    pthread_mutex_lock(&gContPrefsLock);
    CFMutableDictionaryRef dict = f15GetContainerDictLocked(containerPath, applicationID, true);
    CFPropertyListRef v = dict ? CFDictionaryGetValue(dict, key) : NULL;
    if (v) CFRetain(v);
    pthread_mutex_unlock(&gContPrefsLock);
    return v;
}

void _CFPreferencesSetValueWithContainer(CFStringRef key, CFPropertyListRef value, CFStringRef applicationID, CFStringRef userName, CFStringRef hostName, CFStringRef containerPath) {
    if (!containerPath) { CFPreferencesSetValue(key, value, applicationID, userName, hostName); return; }
    if (!key || !applicationID) return;
    pthread_mutex_lock(&gContPrefsLock);
    CFMutableDictionaryRef dict = f15GetContainerDictLocked(containerPath, applicationID, true);
    if (dict) {
        if (value) CFDictionarySetValue(dict, key, value);
        else CFDictionaryRemoveValue(dict, key);
    }
    pthread_mutex_unlock(&gContPrefsLock);
}

Boolean _CFPreferencesSynchronizeWithContainer(CFStringRef applicationID, CFStringRef userName, CFStringRef hostName, CFStringRef containerPath) {
    if (!containerPath) return CFPreferencesSynchronize(applicationID, userName, hostName);
    if (!applicationID) return false;
    char cont[PATH_MAX] = "", path[PATH_MAX] = "";
    if (!CFStringGetCString(containerPath, cont, sizeof cont, kCFStringEncodingUTF8) || !cont[0]) return false;
    if (!f15ContainerPlistPath(containerPath, applicationID, path, sizeof path)) return false;
    pthread_mutex_lock(&gContPrefsLock);
    CFMutableDictionaryRef dict = f15GetContainerDictLocked(containerPath, applicationID, true);
    CFDataRef data = dict ? CFPropertyListCreateData(kCFAllocatorDefault, dict, kCFPropertyListBinaryFormat_v1_0, 0, NULL) : NULL;
    pthread_mutex_unlock(&gContPrefsLock);
    if (!data) return false;
    f15EnsureParentDirs(cont);
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof tmp, "%s.tmp.%d", path, (int)getpid());
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { CFRelease(data); return false; }
    const UInt8 *p = CFDataGetBytePtr(data);
    CFIndex rem = CFDataGetLength(data);
    Boolean ok = true;
    while (rem > 0) {
        ssize_t n = write(fd, p, (size_t)rem);
        if (n <= 0) { if (n < 0 && errno == EINTR) continue; ok = false; break; }
        p += n; rem -= n;
    }
    if (close(fd) != 0) ok = false;
    CFRelease(data);
    if (!ok || rename(tmp, path) != 0) { unlink(tmp); return false; }
    return true;
}

CFPropertyListRef _CFPreferencesCopyAppValueWithContainer(CFStringRef key, CFStringRef applicationID, CFStringRef containerPath) {
    if (!containerPath) return CFPreferencesCopyAppValue(key, applicationID);
    return _CFPreferencesCopyValueWithContainer(key, applicationID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost, containerPath);
}

void _CFPreferencesSetAppValueWithContainer(CFStringRef key, CFPropertyListRef value, CFStringRef applicationID, CFStringRef containerPath) {
    if (!containerPath) { CFPreferencesSetAppValue(key, value, applicationID); return; }
    _CFPreferencesSetValueWithContainer(key, value, applicationID, kCFPreferencesCurrentUser, kCFPreferencesAnyHost, containerPath);
}

Boolean _CFPreferencesGetAppBooleanValueWithContainer(CFStringRef key, CFStringRef applicationID, CFStringRef containerPath, Boolean *keyExistsAndHasValidFormat) {
    if (!containerPath) return CFPreferencesGetAppBooleanValue(key, applicationID, keyExistsAndHasValidFormat);
    Boolean localValid = false;
    Boolean *vp = keyExistsAndHasValidFormat ? keyExistsAndHasValidFormat : &localValid;
    CFPropertyListRef v = _CFPreferencesCopyAppValueWithContainer(key, applicationID, containerPath);
    if (!v) { *vp = false; return false; }
    Boolean res = false;
    CFTypeID tid = CFGetTypeID(v);
    if (tid == CFBooleanGetTypeID()) {
        res = (v == kCFBooleanTrue);
        *vp = true;
    } else if (tid == CFNumberGetTypeID()) {
        if (CFNumberIsFloatType((CFNumberRef)v)) {
            *vp = false;
        } else {
            int iv = 0;
            CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &iv);
            res = (iv != 0);
            *vp = true;
        }
    } else if (tid == CFStringGetTypeID()) {
        if (CFStringCompare((CFStringRef)v, CFSTR("true"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
            CFStringCompare((CFStringRef)v, CFSTR("YES"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            res = true; *vp = true;
        } else if (CFStringCompare((CFStringRef)v, CFSTR("false"), kCFCompareCaseInsensitive) == kCFCompareEqualTo ||
                   CFStringCompare((CFStringRef)v, CFSTR("NO"), kCFCompareCaseInsensitive) == kCFCompareEqualTo) {
            res = false; *vp = true;
        } else {
            *vp = false;
        }
    } else {
        *vp = false;
    }
    CFRelease(v);
    return res;
}

CFArrayRef _CFPreferencesCopyKeyListWithContainer(CFStringRef applicationID, CFStringRef userName, CFStringRef hostName, CFStringRef containerPath) {
    if (!containerPath) return CFPreferencesCopyKeyList(applicationID, userName, hostName);
    if (!applicationID) return NULL;
    pthread_mutex_lock(&gContPrefsLock);
    CFMutableDictionaryRef dict = f15GetContainerDictLocked(containerPath, applicationID, true);
    CFIndex n = dict ? CFDictionaryGetCount(dict) : 0;
    CFArrayRef arr = NULL;
    if (n > 0) {
        CFTypeRef *keys = (CFTypeRef *)malloc(sizeof(CFTypeRef) * (size_t)n);
        if (keys) {
            CFDictionaryGetKeysAndValues(dict, (const void **)keys, NULL);
            arr = CFArrayCreate(kCFAllocatorDefault, (const void **)keys, n, &kCFTypeArrayCallBacks);
            free(keys);
        }
    }
    pthread_mutex_unlock(&gContPrefsLock);
    return arr;
}

CFDictionaryRef _CFPreferencesCopyMultipleWithContainer(CFArrayRef keysToFetch, CFStringRef applicationID, CFStringRef userName, CFStringRef hostName, CFStringRef containerPath) {
    if (!containerPath) return CFPreferencesCopyMultiple(keysToFetch, applicationID, userName, hostName);
    if (!applicationID) return NULL;
    pthread_mutex_lock(&gContPrefsLock);
    CFMutableDictionaryRef dict = f15GetContainerDictLocked(containerPath, applicationID, true);
    CFDictionaryRef out = NULL;
    if (dict) {
        if (!keysToFetch) {
            out = CFDictionaryCreateCopy(kCFAllocatorDefault, dict);
        } else {
            CFMutableDictionaryRef sub = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFIndex n = CFArrayGetCount(keysToFetch);
            for (CFIndex i = 0; i < n; i++) {
                CFStringRef k = (CFStringRef)CFArrayGetValueAtIndex(keysToFetch, i);
                CFTypeRef v = CFDictionaryGetValue(dict, k);
                if (v) CFDictionarySetValue(sub, k, v);
            }
            out = sub;
        }
    }
    pthread_mutex_unlock(&gContPrefsLock);
    return out;
}

void _CFPreferencesFlushCachesForIdentifier(CFStringRef applicationID) {
    (void)applicationID;
    CFPreferencesFlushCaches();
    pthread_mutex_lock(&gContPrefsLock);
    if (gContPrefsMap) CFDictionaryRemoveAllValues(gContPrefsMap);
    pthread_mutex_unlock(&gContPrefsLock);
}

void _CFPrefSetInvalidPropertyListDeletionEnabled(Boolean enabled) {
    gPrefInvalidPlistDelete = enabled;
}

void _CFPrefsSetSynchronizeIsSynchronous(Boolean sync) {
    gPrefsSyncIsSynchronous = sync;
}

void _CFPrefsSynchronizeForProcessTermination(void) {
    pthread_mutex_lock(&gContPrefsLock);
    CFIndex n = gContPrefsMap ? CFDictionaryGetCount(gContPrefsMap) : 0;
    pthread_mutex_unlock(&gContPrefsLock);
    (void)n;
}
