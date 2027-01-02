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
#include <sys/mount.h>
#include <sys/attr.h>
#include <sys/time.h>
#include <sys/xattr.h>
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

extern void *__CFURLResourceInfoPtr(CFURLRef url);
extern void __CFURLSetResourceInfoPtr(CFURLRef url, void *ptr);
extern const CFStringRef kCFURLKeysOfUnsetValuesKey;

static CFErrorRef f32CocoaError(CFIndex code) {
    return CFErrorCreate(kCFAllocatorDefault, CFSTR("NSCocoaErrorDomain"), code, NULL);
}

static CFMutableDictionaryRef f32TempCacheForURL(CFURLRef url, Boolean create) {
    if (!url) return NULL;
    void *p = __CFURLResourceInfoPtr(url);
    if (p) return (CFMutableDictionaryRef)p;
    if (!create) return NULL;
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    __CFURLSetResourceInfoPtr(url, dict);
    void *now = __CFURLResourceInfoPtr(url);
    if (now != dict) {
        CFRelease(dict);
        return now ? (CFMutableDictionaryRef)now : NULL;
    }
    CFRelease(dict);
    return dict;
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

static Boolean f32PathOfURL(CFURLRef url, char *path, size_t cap) {
    if (!url) return false;
    CFStringRef scheme = CFURLCopyScheme(url);
    if (scheme) {
        Boolean isFile = CFStringCompare(scheme, CFSTR("file"), 0) == kCFCompareEqualTo;
        CFRelease(scheme);
        if (!isFile) return false;
    }
    CFStringRef pathStr = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    if (!pathStr) return false;
    Boolean ok = CFStringGetCString(pathStr, path, cap, kCFStringEncodingUTF8);
    CFRelease(pathStr);
    return ok;
}

static void f32PackU64(UInt8 *dst, UInt64 v) {
    for (int i = 0; i < 8; i++) dst[i] = (UInt8)(v >> (56 - 8 * i));
}

static const char *f32VolumeName(void) {
    static char name[256] = "";
    static Boolean tried = false;
    if (tried) return name;
    tried = true;
#ifdef ATTR_VOL_NAME
    {
        struct attrlist al;
        memset(&al, 0, sizeof al);
        al.bitmapcount = ATTR_BIT_MAP_COUNT;
        al.volattr = ATTR_VOL_NAME;
        char buf[512];
        memset(buf, 0, sizeof buf);
        (void)getattrlist("/", &al, buf, sizeof buf, 0);
        uint32_t total = 0;
        memcpy(&total, buf, sizeof total);
        if (total >= 16 && total <= sizeof buf) {
            const size_t offs[] = { 8, 4 };
            for (size_t oi = 0; oi < sizeof offs / sizeof offs[0] && !name[0]; oi++) {
                size_t off = offs[oi];
                uint32_t alen = 0;
                memcpy(&alen, buf + off, sizeof alen);
                if (alen <= 1 || alen > 256 || off + sizeof(uint32_t) + alen > total) continue;
                const char *data = buf + off + sizeof(uint32_t);
                if (data[alen - 1] != '\0' || !data[0]) continue;
                Boolean printable = true;
                for (uint32_t i = 0; i + 1 < alen; i++)
                    if (data[i] < 32 || data[i] > 126) { printable = false; break; }
                if (printable) snprintf(name, sizeof name, "%s", data);
            }
        }
    }
#endif
    return name;
}

static Boolean f32KeyIsKnown(CFStringRef key) {
    CFStringRef known[] = { kCFURLNameKey, kCFURLLocalizedNameKey, kCFURLPathKey, kCFURLCanonicalPathKey, kCFURLIsRegularFileKey, kCFURLIsDirectoryKey, kCFURLIsSymbolicLinkKey, kCFURLIsVolumeKey, kCFURLIsPackageKey, kCFURLIsHiddenKey, kCFURLHasHiddenExtensionKey, kCFURLIsExecutableKey, kCFURLIsReadableKey, kCFURLIsWritableKey, kCFURLFileSizeKey, kCFURLTotalFileSizeKey, kCFURLFileAllocatedSizeKey, kCFURLPreferredIOBlockSizeKey, kCFURLLinkCountKey, kCFURLTypeIdentifierKey, kCFURLLocalizedTypeDescriptionKey, kCFURLCreationDateKey, kCFURLContentModificationDateKey, kCFURLContentAccessDateKey, kCFURLAttributeModificationDateKey, kCFURLParentDirectoryURLKey, kCFURLVolumeURLKey, kCFURLFileSecurityKey, kCFURLIsSystemImmutableKey, kCFURLIsUserImmutableKey, kCFURLIsExcludedFromBackupKey, kCFURLFileResourceIdentifierKey, kCFURLVolumeIdentifierKey, kCFURLGenerationIdentifierKey, kCFURLDocumentIdentifierKey, kCFURLAddedToDirectoryDateKey, kCFURLLabelNumberKey, kCFURLLocalizedLabelKey, kCFURLCustomIconKey, kCFURLEffectiveIconKey, kCFURLTagNamesKey, kCFURLQuarantinePropertiesKey };
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++)
        if (keyIs(key, known[i])) return true;
    return false;
}

Boolean CFURLCopyResourcePropertyForKey(CFURLRef url, CFStringRef key, void *propertyValueTypeRefPtr, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!url || !key || !propertyValueTypeRefPtr) return false;
    CFTypeRef *out = (CFTypeRef *)propertyValueTypeRefPtr;
    *out = NULL;

    CFMutableDictionaryRef tempCache = f32TempCacheForURL(url, false);
    if (tempCache) {
        CFTypeRef tv = CFDictionaryGetValue(tempCache, key);
        if (tv) {
            *out = (CFTypeRef)CFRetain(tv);
            return true;
        }
    }

    char path[PATH_MAX] = "";
    if (!f32PathOfURL(url, path, sizeof path)) return true;

    if (keyIs(key, kCFURLPathKey)) {
        *out = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, path, kCFStringEncodingUTF8);
        return true;
    }
    if (keyIs(key, kCFURLIsExcludedFromBackupKey)) {
        struct stat bst;
        if (lstat(path, &bst) != 0) {
            if (error) *error = f32CocoaError(260);
            return false;
        }
        ssize_t xr = getxattr(path, "com.apple.metadata:com_apple_backup_excludeItem",
                              NULL, 0, 0, XATTR_NOFOLLOW);
        *out = boolVal(xr >= 0);
        return true;
    }
    if (keyIs(key, kCFURLCustomIconKey)) {
        return true;
    }

    struct stat lst;
    if (lstat(path, &lst) != 0) {
        if (!f32KeyIsKnown(key)) return true;
        if (error) *error = f32CocoaError(260);
        return false;
    }
    const struct stat *st = &lst;
    Boolean isDir = S_ISDIR(st->st_mode);
    Boolean isReg = S_ISREG(st->st_mode);
    Boolean isLnk = S_ISLNK(st->st_mode);
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    char parentPath[PATH_MAX] = "";
    if (slash && slash != path) {
        size_t n = (size_t)(slash - path);
        if (n >= sizeof parentPath) n = sizeof parentPath - 1;
        memcpy(parentPath, path, n);
        parentPath[n] = '\0';
    } else {
        snprintf(parentPath, sizeof parentPath, "/");
    }

    if (keyIs(key, kCFURLNameKey) || keyIs(key, kCFURLLocalizedNameKey)) {
        if (strcmp(path, "/") == 0) {
            *out = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, f32VolumeName(), kCFStringEncodingUTF8);
        } else {
            *out = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, base, kCFStringEncodingUTF8);
        }
    } else if (keyIs(key, kCFURLCanonicalPathKey)) {
        char rp[PATH_MAX];
        if (realpath(parentPath, rp)) {
            char joined[PATH_MAX];
            if (strcmp(path, "/") == 0) snprintf(joined, sizeof joined, "%s", rp);
            else snprintf(joined, sizeof joined, "%s/%s", rp, base);
            *out = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, joined, kCFStringEncodingUTF8);
        }
    } else if (keyIs(key, kCFURLIsDirectoryKey)) {
        *out = boolVal(isDir);
    } else if (keyIs(key, kCFURLIsRegularFileKey)) {
        *out = boolVal(isReg);
    } else if (keyIs(key, kCFURLIsSymbolicLinkKey)) {
        *out = boolVal(isLnk);
    } else if (keyIs(key, kCFURLIsVolumeKey)) {
        Boolean vol = (strcmp(path, "/") == 0);
        if (!vol) {
            struct stat pst;
            vol = (stat(parentPath, &pst) == 0 && pst.st_dev != st->st_dev);
        }
        *out = boolVal(vol);
    } else if (keyIs(key, kCFURLIsPackageKey)) {
        Boolean pkg = false;
        if (isDir) {
            const char *exts[] = { ".app", ".bundle", ".framework", ".kext", ".prefPane", ".xpc", ".plugin", ".appex" };
            size_t bl = strlen(base);
            for (size_t i = 0; i < sizeof exts / sizeof exts[0]; i++) {
                size_t el = strlen(exts[i]);
                if (bl > el && strcmp(base + bl - el, exts[i]) == 0) { pkg = true; break; }
            }
        }
        *out = boolVal(pkg);
    } else if (keyIs(key, kCFURLIsHiddenKey)) {
        unsigned int flags = 0;
#ifdef UF_HIDDEN
        flags = (unsigned int)st->st_flags;
#endif
        *out = boolVal((base[0] == '.' && base[1] != '\0') || (flags & 0x8000 /* UF_HIDDEN */));
    } else if (keyIs(key, kCFURLHasHiddenExtensionKey)) {
        *out = boolVal(false);
    } else if (keyIs(key, kCFURLIsExecutableKey)) {
        *out = boolVal((st->st_mode & 0111) != 0);
    } else if (keyIs(key, kCFURLIsReadableKey)) {
        *out = boolVal(access(path, R_OK) == 0);
    } else if (keyIs(key, kCFURLIsWritableKey)) {
        *out = boolVal(access(path, W_OK) == 0);
    } else if (keyIs(key, kCFURLFileSizeKey) || keyIs(key, kCFURLTotalFileSizeKey)) {
        if (!isDir) *out = numVal((long long)st->st_size);
    } else if (keyIs(key, kCFURLFileAllocatedSizeKey)) {
        if (!isDir) *out = numVal(isLnk ? 0 : (long long)st->st_blocks * 512);
    } else if (keyIs(key, kCFURLPreferredIOBlockSizeKey)) {
        *out = numVal(1048576);
    } else if (keyIs(key, kCFURLLinkCountKey)) {
        *out = numVal(isDir ? 1 : (long long)st->st_nlink);
    } else if (keyIs(key, kCFURLTypeIdentifierKey)) {
        *out = (CFTypeRef)CFStringCreateWithCString(kCFAllocatorDefault, f15UTIForPath(path, isDir), kCFStringEncodingUTF8);
    } else if (keyIs(key, kCFURLContentModificationDateKey)) {
        *out = dateVal(st->st_mtime);
    } else if (keyIs(key, kCFURLCreationDateKey)) {
        time_t bt = st->st_birthtimespec.tv_sec;
        *out = dateVal(bt > 0 ? bt : st->st_ctime);
    } else if (keyIs(key, kCFURLContentAccessDateKey)) {
        *out = dateVal(st->st_atime);
    } else if (keyIs(key, kCFURLAttributeModificationDateKey)) {
        *out = dateVal(st->st_ctime);
    } else if (keyIs(key, kCFURLAddedToDirectoryDateKey)) {
        struct stat pst;
        *out = dateVal(stat(parentPath, &pst) == 0 ? pst.st_mtime : lst.st_mtime);
    } else if (keyIs(key, kCFURLParentDirectoryURLKey)) {
        if (strcmp(path, "/") != 0) {
            char rp[PATH_MAX];
            if (realpath(parentPath, rp)) {
                char withSlash[PATH_MAX];
                snprintf(withSlash, sizeof withSlash, "%s/", rp);
                *out = (CFTypeRef)CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)withSlash, strlen(withSlash), true);
            }
        }
    } else if (keyIs(key, kCFURLVolumeURLKey)) {
        struct statfs fsb;
        const char *mp = "/";
        char mpbuf[PATH_MAX] = "";
        if (statfs(path, &fsb) == 0 && fsb.f_mntonname[0]) {
            if (strcmp(fsb.f_mntonname, "/System/Volumes/Data") == 0) mp = "/";
            else {
                snprintf(mpbuf, sizeof mpbuf, "%s", fsb.f_mntonname);
                mp = mpbuf;
            }
        }
        *out = (CFTypeRef)CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault, (const UInt8 *)mp, strlen(mp), true);
    } else if (keyIs(key, kCFURLFileSecurityKey)) {
        CFFileSecurityRef fs = CFFileSecurityCreate(kCFAllocatorDefault);
        if (fs) {
            CFFileSecuritySetOwner(fs, st->st_uid);
            CFFileSecuritySetGroup(fs, st->st_gid);
            CFFileSecuritySetMode(fs, st->st_mode);
            *out = (CFTypeRef)fs;
        }
    } else if (keyIs(key, kCFURLIsSystemImmutableKey)) {
        *out = boolVal((st->st_flags & 0x00020000 /* SF_IMMUTABLE */) != 0);
    } else if (keyIs(key, kCFURLIsUserImmutableKey)) {
        *out = boolVal((st->st_flags & 0x00000002 /* UF_IMMUTABLE */) != 0);
    } else if (keyIs(key, kCFURLFileResourceIdentifierKey)) {
        UInt8 buf[16];
        f32PackU64(buf, (UInt64)st->st_dev);
        f32PackU64(buf + 8, (UInt64)st->st_ino);
        *out = (CFTypeRef)CFDataCreate(kCFAllocatorDefault, buf, 16);
    } else if (keyIs(key, kCFURLVolumeIdentifierKey)) {
        struct statfs fsb;
        UInt8 buf[8];
        dev_t vdev = st->st_dev;
        if (statfs(path, &fsb) == 0) {
            struct stat mst;
            if (stat(fsb.f_mntonname, &mst) == 0) vdev = mst.st_dev;
        }
        f32PackU64(buf, (UInt64)vdev);
        *out = (CFTypeRef)CFDataCreate(kCFAllocatorDefault, buf, 8);
    } else if (keyIs(key, kCFURLGenerationIdentifierKey)) {
        UInt8 buf[12];
        f32PackU64(buf, (UInt64)st->st_ino);
        UInt32 gen = (UInt32)st->st_gen;
        for (int i = 0; i < 4; i++) buf[8 + i] = (UInt8)(gen >> (24 - 8 * i));
        *out = (CFTypeRef)CFDataCreate(kCFAllocatorDefault, buf, 12);
    } else if (keyIs(key, kCFURLLabelNumberKey)) {
        *out = numVal(0);
    }
    return true;
}

CFDictionaryRef CFURLCopyResourcePropertiesForKeys(CFURLRef url, CFArrayRef keys, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!url) {
        if (error) *error = f32CocoaError(256);
        return NULL;
    }
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    if (!keys) {
        /* macOS 26 requests this standard set when keys is NULL (host probe:
           out/F65/urlprops-*.txt); Path/CanonicalPath/Security/VolumeIdentifier
           and the rest of f32KeyIsKnown's list are not part of it. */
        CFStringRef standard[] = {
            kCFURLNameKey, kCFURLLocalizedNameKey, kCFURLIsRegularFileKey,
            kCFURLIsDirectoryKey, kCFURLIsSymbolicLinkKey, kCFURLIsVolumeKey,
            kCFURLIsPackageKey, kCFURLIsHiddenKey, kCFURLHasHiddenExtensionKey,
            kCFURLIsExecutableKey, kCFURLIsReadableKey, kCFURLIsWritableKey,
            kCFURLFileSizeKey, kCFURLTotalFileSizeKey, kCFURLFileAllocatedSizeKey,
            kCFURLPreferredIOBlockSizeKey, kCFURLLinkCountKey,
            kCFURLTypeIdentifierKey, kCFURLCreationDateKey,
            kCFURLContentModificationDateKey, kCFURLContentAccessDateKey,
            kCFURLAttributeModificationDateKey, kCFURLParentDirectoryURLKey,
            kCFURLVolumeURLKey, kCFURLIsSystemImmutableKey,
            kCFURLIsUserImmutableKey, kCFURLIsExcludedFromBackupKey,
            kCFURLFileResourceIdentifierKey, kCFURLGenerationIdentifierKey,
            kCFURLAddedToDirectoryDateKey, kCFURLLabelNumberKey,
        };
        for (size_t i = 0; i < sizeof standard / sizeof standard[0]; i++) {
            CFTypeRef val = NULL;
            CFErrorRef oneErr = NULL;
            if (!CFURLCopyResourcePropertyForKey(url, standard[i], &val, &oneErr)) {
                if (val) CFRelease(val);
                CFRelease(dict);
                if (error) *error = oneErr;
                else if (oneErr) CFRelease(oneErr);
                return NULL;
            }
            if (val) {
                CFDictionarySetValue(dict, standard[i], val);
                CFRelease(val);
            }
        }
        return (CFDictionaryRef)dict;
    }
    CFIndex n = CFArrayGetCount(keys);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef key = (CFStringRef)CFArrayGetValueAtIndex(keys, i);
        CFTypeRef val = NULL;
        CFErrorRef oneErr = NULL;
        if (!CFURLCopyResourcePropertyForKey(url, key, &val, &oneErr)) {
            if (val) CFRelease(val);
            CFRelease(dict);
            if (error) *error = oneErr;
            else if (oneErr) CFRelease(oneErr);
            return NULL;
        }
        if (val) {
            CFDictionarySetValue(dict, key, val);
            CFRelease(val);
        }
    }
    return (CFDictionaryRef)dict;
}

static CFErrorRef f32CocoaWriteError(int err) {
    CFIndex code = 512; /* NSFileWriteUnknownError */
    if (err == ENOENT) code = 4; /* NSFileNoSuchFileError */
    else if (err == EACCES || err == EPERM) code = 513; /* NSFileWriteNoPermissionError */
    else if (err == EROFS) code = 642; /* NSFileWriteVolumeReadOnlyError */
    return f32CocoaError(code);
}

Boolean CFURLSetResourcePropertyForKey(CFURLRef url, CFStringRef key, CFTypeRef propertyValue, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!url || !key) return false;
    char path[PATH_MAX] = "";
    if (!f32PathOfURL(url, path, sizeof path)) return true;
    struct stat lst;
    if (lstat(path, &lst) != 0) {
        if (error) *error = f32CocoaWriteError(errno);
        return false;
    }
    if (keyIs(key, kCFURLIsHiddenKey)) {
        if (propertyValue != kCFBooleanTrue && propertyValue != kCFBooleanFalse) {
            if (error) *error = f32CocoaError(512);
            return false;
        }
        unsigned int flags = (unsigned int)lst.st_flags;
        if (propertyValue == kCFBooleanTrue) flags |= 0x8000u; /* UF_HIDDEN */
        else flags &= ~0x8000u;
        if (chflags(path, flags) != 0) {
            if (error) *error = f32CocoaWriteError(errno);
            return false;
        }
        return true;
    }
    if (keyIs(key, kCFURLIsUserImmutableKey)) {
        if (propertyValue != kCFBooleanTrue && propertyValue != kCFBooleanFalse) {
            if (error) *error = f32CocoaError(512);
            return false;
        }
        unsigned int flags = (unsigned int)lst.st_flags;
        if (propertyValue == kCFBooleanTrue) flags |= 0x00000002u; /* UF_IMMUTABLE */
        else flags &= ~0x00000002u;
        if (chflags(path, flags) != 0) {
            if (error) *error = f32CocoaWriteError(errno);
            return false;
        }
        return true;
    }
    if (keyIs(key, kCFURLContentModificationDateKey)) {
        if (!propertyValue || CFGetTypeID(propertyValue) != CFDateGetTypeID()) {
            if (error) *error = f32CocoaError(512);
            return false;
        }
        double ts = CFDateGetAbsoluteTime((CFDateRef)propertyValue) + 978307200.0;
        time_t sec = (time_t)ts;
        suseconds_t usec = (suseconds_t)((ts - (double)sec) * 1e6);
        if (usec < 0) { sec -= 1; usec += 1000000; }
        struct timeval tv[2];
        tv[0].tv_sec = lst.st_atimespec.tv_sec;
        tv[0].tv_usec = (suseconds_t)(lst.st_atimespec.tv_nsec / 1000);
        tv[1].tv_sec = sec;
        tv[1].tv_usec = usec;
        if (utimes(path, tv) != 0) {
            if (error) *error = f32CocoaWriteError(errno);
            return false;
        }
        return true;
    }
    if (keyIs(key, kCFURLCreationDateKey)) {
        if (!propertyValue || CFGetTypeID(propertyValue) != CFDateGetTypeID()) {
            if (error) *error = f32CocoaError(512);
            return false;
        }
        double ts = CFDateGetAbsoluteTime((CFDateRef)propertyValue) + 978307200.0;
        struct timespec cr;
        cr.tv_sec = (time_t)ts;
        cr.tv_nsec = (long)((ts - (double)cr.tv_sec) * 1e9);
        if (cr.tv_nsec < 0) { cr.tv_sec -= 1; cr.tv_nsec += 1000000000L; }
        struct attrlist al;
        memset(&al, 0, sizeof al);
        al.bitmapcount = ATTR_BIT_MAP_COUNT;
        al.commonattr = ATTR_CMN_CRTIME;
        if (setattrlist(path, &al, &cr, sizeof cr, 0) != 0) {
            if (error) *error = f32CocoaWriteError(errno);
            return false;
        }
        return true;
    }
    if (keyIs(key, kCFURLIsExcludedFromBackupKey)) {
        if (propertyValue != kCFBooleanTrue && propertyValue != kCFBooleanFalse) {
            if (error) *error = f32CocoaError(512);
            return false;
        }
        static const char kBackupAttr[] = "com.apple.metadata:com_apple_backup_excludeItem";
        if (propertyValue == kCFBooleanTrue) {
            static const char kBackupVal[] = "com.apple.backupd";
            if (setxattr(path, kBackupAttr, kBackupVal, sizeof(kBackupVal) - 1, 0, XATTR_NOFOLLOW) != 0) {
                if (error) *error = f32CocoaWriteError(errno);
                return false;
            }
        } else {
            if (removexattr(path, kBackupAttr, XATTR_NOFOLLOW) != 0 && errno != ENOATTR) {
                if (error) *error = f32CocoaWriteError(errno);
                return false;
            }
        }
        return true;
    }
    /* Match macOS: unknown or read-only keys are ignored and return true. */
    return true;
}

Boolean CFURLSetResourcePropertiesForKeys(CFURLRef url, CFDictionaryRef keyedPropertyValues, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!url || !keyedPropertyValues) {
        if (error) *error = f32CocoaError(256);
        return false;
    }
    CFIndex n = CFDictionaryGetCount(keyedPropertyValues);
    CFMutableArrayRef unset = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    const void **keys = NULL;
    const void **vals = NULL;
    if (n > 0) {
        keys = (const void **)malloc(sizeof(void *) * (size_t)n);
        vals = (const void **)malloc(sizeof(void *) * (size_t)n);
        CFDictionaryGetKeysAndValues(keyedPropertyValues, keys, vals);
    }
    for (CFIndex i = 0; i < n; i++) {
        if (!CFURLSetResourcePropertyForKey(url, (CFStringRef)keys[i], (CFTypeRef)vals[i], NULL))
            CFArrayAppendValue(unset, keys[i]);
    }
    free(keys);
    free(vals);
    if (CFArrayGetCount(unset) > 0) {
        if (error) {
            CFTypeRef kv[1] = { kCFURLKeysOfUnsetValuesKey };
            CFTypeRef vv[1] = { unset };
            CFDictionaryRef ui = CFDictionaryCreate(kCFAllocatorDefault, kv, vv, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            *error = CFErrorCreate(kCFAllocatorDefault, CFSTR("NSCocoaErrorDomain"), 4, ui);
            if (ui) CFRelease(ui);
        }
        CFRelease(unset);
        return false;
    }
    CFRelease(unset);
    return true;
}

void CFURLSetTemporaryResourcePropertyForKey(CFURLRef url, CFStringRef key, CFTypeRef propertyValue) {
    if (!url || !key) return;
    CFMutableDictionaryRef cache = f32TempCacheForURL(url, propertyValue != NULL);
    if (!cache) return;
    if (propertyValue) CFDictionarySetValue(cache, key, propertyValue);
    else CFDictionaryRemoveValue(cache, key);
}

void CFURLClearResourcePropertyCache(CFURLRef url) {
    CFMutableDictionaryRef cache = f32TempCacheForURL(url, false);
    if (cache) CFDictionaryRemoveAllValues(cache);
}

void CFURLClearResourcePropertyCacheForKey(CFURLRef url, CFStringRef key) {
    if (!key) return;
    CFMutableDictionaryRef cache = f32TempCacheForURL(url, false);
    if (cache) CFDictionaryRemoveValue(cache, key);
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
