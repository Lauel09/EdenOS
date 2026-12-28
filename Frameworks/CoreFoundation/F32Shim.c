// SPDX-License-Identifier: MPL-2.0
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFError.h>
#include <CoreFoundation/CFPropertyList.h>
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFDate.h>
#include <CoreFoundation/CFNumber.h>
#include <CoreFoundation/CFURL.h>
#include <CoreFoundation/CFBundle.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <limits.h>
#include <pthread.h>

struct FSRef {
    unsigned char hidden[80];
};

extern CFStringRef CFBundleCopyLocalizedStringForLocalization(CFBundleRef bundle, CFStringRef key, CFStringRef value, CFStringRef tableName, CFStringRef localizationName);

/* Exported for CoreServices' FSRef bridge (see _CFURLGetFSRefFromPath below). */
Boolean _CFURLGetFSRefFromPath(const char *path, uint64_t dev, uint64_t ino, struct FSRef *fsRef);

static CFErrorRef f32Err(CFIndex code) {
    return CFErrorCreate(kCFAllocatorDefault, CFSTR("NSCocoaErrorDomain"), code, NULL);
}

static Boolean f32PathOfURL(CFURLRef url, char *path, size_t cap) {
    if (!url) return false;
    CFStringRef scheme = CFURLCopyScheme(url);
    if (scheme) {
        Boolean isFile = CFStringCompare(scheme, CFSTR("file"), 0) == kCFCompareEqualTo;
        CFRelease(scheme);
        if (!isFile) return false;
    }
    CFStringRef s = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle);
    if (!s) return false;
    Boolean ok = CFStringGetCString(s, path, cap, kCFStringEncodingUTF8);
    CFRelease(s);
    return ok;
}

static CFURLRef f32URLFromPath(CFAllocatorRef alloc, const char *path) {
    return CFURLCreateFromFileSystemRepresentation(alloc, (const UInt8 *)path, strlen(path), false);
}

static void f32ParentDir(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/');
    if (!slash || slash == path) {
        snprintf(out, cap, "/");
        return;
    }
    size_t n = (size_t)(slash - path);
    if (n >= cap) n = cap - 1;
    memcpy(out, path, n);
    out[n] = '\0';
}

static CFStringRef f32Str(const char *s) {
    return CFStringCreateWithCString(kCFAllocatorDefault, s, kCFStringEncodingUTF8);
}

static Boolean f32DictGetStr(CFDictionaryRef d, const char *key, char *buf, size_t cap) {
    CFStringRef k = f32Str(key);
    CFTypeRef v = k ? CFDictionaryGetValue(d, k) : NULL;
    Boolean ok = false;
    if (v && CFGetTypeID(v) == CFStringGetTypeID()) ok = CFStringGetCString((CFStringRef)v, buf, cap, kCFStringEncodingUTF8);
    if (k) CFRelease(k);
    return ok;
}

static long long f32DictGetNum(CFDictionaryRef d, const char *key, long long def) {
    CFStringRef k = f32Str(key);
    CFTypeRef v = k ? CFDictionaryGetValue(d, k) : NULL;
    long long out = def;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &out);
    if (k) CFRelease(k);
    return out;
}

static Boolean f32DictGetBoolish(CFDictionaryRef d, const char *key, Boolean def) {
    CFStringRef k = f32Str(key);
    CFTypeRef v = k ? CFDictionaryGetValue(d, k) : NULL;
    Boolean out = def;
    if (v && CFGetTypeID(v) == CFBooleanGetTypeID()) {
        out = CFBooleanGetValue((CFBooleanRef)v);
    } else if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
        int iv = 0;
        if (CFNumberGetValue((CFNumberRef)v, kCFNumberIntType, &iv)) out = iv != 0;
    }
    if (k) CFRelease(k);
    return out;
}

static void f32DictSetStr(CFMutableDictionaryRef d, const char *key, const char *val) {
    CFStringRef k = f32Str(key);
    CFStringRef v = f32Str(val);
    if (k && v) CFDictionarySetValue(d, k, v);
    if (k) CFRelease(k);
    if (v) CFRelease(v);
}

static void f32DictSetNum(CFMutableDictionaryRef d, const char *key, long long val) {
    CFStringRef k = f32Str(key);
    CFNumberRef v = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &val);
    if (k && v) CFDictionarySetValue(d, k, v);
    if (k) CFRelease(k);
    if (v) CFRelease(v);
}

static CFDictionaryRef f32ParseBookmark(CFDataRef data) {
    if (!data || CFGetTypeID(data) != CFDataGetTypeID() || CFDataGetLength(data) == 0) return NULL;
    CFErrorRef e = NULL;
    CFPropertyListRef pl = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, &e);
    if (e) CFRelease(e);
    if (!pl || CFGetTypeID(pl) != CFDictionaryGetTypeID()) {
        if (pl) CFRelease(pl);
        return NULL;
    }
    CFDictionaryRef dict = (CFDictionaryRef)pl;
    char magic[32] = "";
    if (f32DictGetStr(dict, "EDENBM", magic, sizeof magic) && strcmp(magic, "F32-v1") == 0) {
        return dict;
    }
    /* Legacy NSURL bookmark format: { v=1, path, dev, ino, isDir, volUUID, relPath?, rv? }. */
    if (f32DictGetNum(dict, "v", -1) == 1) {
        char oldPath[PATH_MAX] = "";
        if (f32DictGetStr(dict, "path", oldPath, sizeof oldPath) && oldPath[0]) {
            CFMutableDictionaryRef norm = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (norm) {
                f32DictSetStr(norm, "EDENBM", "F32-v1");
                f32DictSetNum(norm, "suit", 1);
                f32DictSetStr(norm, "kind", "file");
                f32DictSetStr(norm, "abs", oldPath);
                long long dev = f32DictGetNum(dict, "dev", -1);
                long long ino = f32DictGetNum(dict, "ino", -1);
                if (dev >= 0) f32DictSetNum(norm, "dev", dev);
                if (ino >= 0) f32DictSetNum(norm, "ino", ino);
                f32DictSetNum(norm, "isdir", f32DictGetBoolish(dict, "isDir", false) ? 1 : 0);
                char relPath[PATH_MAX] = "";
                if (f32DictGetStr(dict, "relPath", relPath, sizeof relPath)) {
                    f32DictSetStr(norm, "rel", relPath);
                }
            }
            CFRelease(dict);
            return norm;
        }
    }
    CFRelease(dict);
    return NULL;
}

static CFDataRef f32SerializeBookmark(CFDictionaryRef dict) {
    CFErrorRef e = NULL;
    CFDataRef data = CFPropertyListCreateData(kCFAllocatorDefault, dict, kCFPropertyListBinaryFormat_v1_0, 0, &e);
    if (e) CFRelease(e);
    return data;
}

static CFDataRef f32BookmarkCreateCommon(CFURLRef url, CFURLBookmarkCreationOptions options, CFURLRef relativeToURL, CFErrorRef *error) {
    if (error) *error = NULL;
    if (!url) {
        if (error) *error = f32Err(259);
        return NULL;
    }
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    f32DictSetStr(dict, "EDENBM", "F32-v1");
    f32DictSetNum(dict, "suit", (options & kCFURLBookmarkCreationSuitableForBookmarkFile) ? 1 : 0);

    char path[PATH_MAX] = "";
    if (f32PathOfURL(url, path, sizeof path)) {
        struct stat st;
        if (lstat(path, &st) != 0) {
            CFRelease(dict);
            if (error) *error = f32Err(260);
            return NULL;
        }
        char absPath[PATH_MAX] = "";
        {
            char parent[PATH_MAX] = "";
            f32ParentDir(path, parent, sizeof parent);
            const char *slash = strrchr(path, '/');
            const char *base = slash ? slash + 1 : path;
            char rp[PATH_MAX] = "";
            if (realpath(parent, rp)) {
                if (strcmp(path, "/") == 0) snprintf(absPath, sizeof absPath, "%s", rp);
                else snprintf(absPath, sizeof absPath, "%s/%s", rp, base);
            } else snprintf(absPath, sizeof absPath, "%s", path);
        }
        f32DictSetStr(dict, "kind", "file");
        f32DictSetStr(dict, "abs", absPath);
        f32DictSetNum(dict, "dev", (long long)st.st_dev);
        f32DictSetNum(dict, "ino", (long long)st.st_ino);
        f32DictSetNum(dict, "isdir", S_ISDIR(st.st_mode) ? 1 : 0);
        char relBase[PATH_MAX] = "";
        if (relativeToURL && f32PathOfURL(relativeToURL, relBase, sizeof relBase)) {
            char relAbs[PATH_MAX] = "";
            const char *base = realpath(relBase, relAbs) ? relAbs : relBase;
            char baseSlash[PATH_MAX];
            snprintf(baseSlash, sizeof baseSlash, "%s/", base);
            size_t bl = strlen(baseSlash);
            if (strncmp(absPath, base, strlen(base)) == 0 && absPath[strlen(base)] == '/')
                f32DictSetStr(dict, "rel", absPath + bl);
            else if (strcmp(absPath, base) == 0)
                f32DictSetStr(dict, "rel", "");
        }
    } else {
        CFStringRef absStr = CFURLGetString(url);
        char buf[PATH_MAX] = "";
        if (absStr) CFStringGetCString(absStr, buf, sizeof buf, kCFStringEncodingUTF8);
        f32DictSetStr(dict, "kind", "url");
        f32DictSetStr(dict, "abs", buf);
    }
    CFDataRef data = f32SerializeBookmark(dict);
    CFRelease(dict);
    if (!data && error) *error = f32Err(259);
    return data;
}

CFDataRef CFURLCreateBookmarkData(CFAllocatorRef allocator, CFURLRef url, CFURLBookmarkCreationOptions options, CFArrayRef resourcePropertiesToInclude, CFURLRef relativeToURL, CFErrorRef *error) {
    (void)allocator;
    (void)resourcePropertiesToInclude;
    return f32BookmarkCreateCommon(url, options, relativeToURL, error);
}

static Boolean f32ResolveBookmarkPath(CFDictionaryRef dict, CFURLRef relativeToURL, char *outPath, size_t cap, Boolean *staleOut) {
    char absPath[PATH_MAX] = "";
    if (!f32DictGetStr(dict, "abs", absPath, sizeof absPath)) return false;
    char rel[PATH_MAX] = "";
    Boolean hasRel = f32DictGetStr(dict, "rel", rel, sizeof rel);
    long long dev = f32DictGetNum(dict, "dev", -1);
    long long ino = f32DictGetNum(dict, "ino", -1);

    char candRel[PATH_MAX] = "";
    Boolean hasCandRel = false;
    if (hasRel && relativeToURL) {
        char rp[PATH_MAX] = "";
        if (f32PathOfURL(relativeToURL, rp, sizeof rp)) {
            if (rp[0] && rel[0]) {
                size_t rl = strlen(rp);
                if (rp[rl - 1] == '/') snprintf(candRel, sizeof candRel, "%s%s", rp, rel);
                else snprintf(candRel, sizeof candRel, "%s/%s", rp, rel);
                hasCandRel = true;
            }
        }
    }

    if (hasCandRel) {
        struct stat st;
        if (lstat(candRel, &st) == 0) {
            snprintf(outPath, cap, "%s", candRel);
            if (staleOut) {
                *staleOut = ((long long)st.st_ino != ino || (long long)st.st_dev != dev);
            }
            return true;
        }
    }
    {
        struct stat st;
        if (lstat(absPath, &st) == 0 &&
            (long long)st.st_ino == ino && (long long)st.st_dev == dev) {
            snprintf(outPath, cap, "%s", absPath);
            if (staleOut) *staleOut = false;
            return true;
        }
    }

    const char *searchDirs[2];
    char parentAbs[PATH_MAX] = "";
    char parentCand[PATH_MAX] = "";
    int nd = 0;
    f32ParentDir(absPath, parentAbs, sizeof parentAbs);
    searchDirs[nd++] = parentAbs;
    if (hasCandRel) {
        f32ParentDir(candRel, parentCand, sizeof parentCand);
        if (strcmp(parentCand, parentAbs) != 0) searchDirs[nd++] = parentCand;
    }
    for (int i = 0; i < nd; i++) {
        DIR *dir = opendir(searchDirs[i]);
        if (!dir) continue;
        struct dirent *ent;
        Boolean found = false;
        while ((ent = readdir(dir)) != NULL) {
            if (ent->d_name[0] == '.') continue;
            char full[PATH_MAX];
            snprintf(full, sizeof full, "%s/%s", searchDirs[i], ent->d_name);
            struct stat st;
            if (lstat(full, &st) == 0 && (long long)st.st_ino == ino && (long long)st.st_dev == dev) {
                snprintf(outPath, cap, "%s", full);
                found = true;
                break;
            }
        }
        closedir(dir);
        if (found) {
            if (staleOut) *staleOut = true;
            return true;
        }
    }
    {
        struct stat st;
        if (lstat(absPath, &st) == 0) {
            snprintf(outPath, cap, "%s", absPath);
            if (staleOut) *staleOut = true;
            return true;
        }
    }
    (void)rel;
    return false;
}

CFURLRef CFURLCreateByResolvingBookmarkData(CFAllocatorRef allocator, CFDataRef bookmark, CFURLBookmarkResolutionOptions options, CFURLRef relativeToURL, CFArrayRef resourcePropertiesToInclude, Boolean *isStalePtr, CFErrorRef *error) {
    (void)options;
    (void)resourcePropertiesToInclude;
    if (error) *error = NULL;
    if (isStalePtr) *isStalePtr = false;
    if (!allocator) allocator = kCFAllocatorDefault;
    CFDictionaryRef dict = f32ParseBookmark(bookmark);
    if (!dict) {
        if (error) *error = f32Err(259);
        return NULL;
    }
    char kind[32] = "";
    f32DictGetStr(dict, "kind", kind, sizeof kind);
    CFURLRef result = NULL;
    if (strcmp(kind, "alias") == 0) {
        if (isStalePtr) *isStalePtr = true;
        if (error) *error = f32Err(4);
    } else if (strcmp(kind, "url") == 0) {
        char absPath[PATH_MAX] = "";
        f32DictGetStr(dict, "abs", absPath, sizeof absPath);
        CFStringRef s = f32Str(absPath);
        result = s ? CFURLCreateWithString(allocator, s, NULL) : NULL;
        if (s) CFRelease(s);
    } else {
        char resolved[PATH_MAX] = "";
        Boolean stale = false;
        if (f32ResolveBookmarkPath(dict, relativeToURL, resolved, sizeof resolved, &stale)) {
            struct stat rst;
            if (lstat(resolved, &rst) == 0 && S_ISDIR(rst.st_mode)) {
                char withSlash[PATH_MAX];
                snprintf(withSlash, sizeof withSlash, "%s/", resolved);
                result = CFURLCreateFromFileSystemRepresentation(allocator, (const UInt8 *)withSlash, strlen(withSlash), true);
            } else {
                result = f32URLFromPath(allocator, resolved);
            }
            if (isStalePtr) *isStalePtr = stale;
        } else {
            if (error) *error = f32Err(4);
        }
    }
    CFRelease(dict);
    return result;
}

CFTypeRef CFURLCreateResourcePropertyForKeyFromBookmarkData(CFAllocatorRef allocator, CFStringRef resourcePropertyKey, CFDataRef bookmark) {
    (void)allocator;
    if (!resourcePropertyKey) return NULL;
    CFDictionaryRef dict = f32ParseBookmark(bookmark);
    if (!dict) return NULL;
    char kind[32] = "";
    f32DictGetStr(dict, "kind", kind, sizeof kind);
    CFTypeRef result = NULL;
    if (strcmp(kind, "file") == 0) {
        char absPath[PATH_MAX] = "";
        if (f32DictGetStr(dict, "abs", absPath, sizeof absPath)) {
            CFURLRef u = f32URLFromPath(kCFAllocatorDefault, absPath);
            if (u) {
                CFURLCopyResourcePropertyForKey(u, resourcePropertyKey, &result, NULL);
                CFRelease(u);
            }
        }
    }
    CFRelease(dict);
    return result;
}

CFDictionaryRef CFURLCreateResourcePropertiesForKeysFromBookmarkData(CFAllocatorRef allocator, CFArrayRef resourcePropertiesToReturn, CFDataRef bookmark) {
    (void)allocator;
    if (!resourcePropertiesToReturn) return NULL;
    CFDictionaryRef dict = f32ParseBookmark(bookmark);
    if (!dict) return NULL;
    CFRelease(dict);
    CFMutableDictionaryRef out = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!out) return NULL;
    CFIndex n = CFArrayGetCount(resourcePropertiesToReturn);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef key = (CFStringRef)CFArrayGetValueAtIndex(resourcePropertiesToReturn, i);
        CFTypeRef v = CFURLCreateResourcePropertyForKeyFromBookmarkData(kCFAllocatorDefault, key, bookmark);
        if (v) {
            CFDictionarySetValue(out, key, v);
            CFRelease(v);
        }
    }
    return (CFDictionaryRef)out;
}

CFDataRef CFURLCreateBookmarkDataFromFile(CFAllocatorRef allocator, CFURLRef fileURL, CFErrorRef *errorRef) {
    (void)allocator;
    if (errorRef) *errorRef = NULL;
    if (!fileURL) {
        if (errorRef) *errorRef = f32Err(260);
        return NULL;
    }
    char path[PATH_MAX] = "";
    if (!f32PathOfURL(fileURL, path, sizeof path)) {
        if (errorRef) *errorRef = f32Err(260);
        return NULL;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (errorRef) *errorRef = f32Err(errno == ENOENT ? 260 : 256);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        fclose(f);
        if (errorRef) *errorRef = f32Err(256);
        return NULL;
    }
    UInt8 *buf = (UInt8 *)malloc((size_t)sz);
    size_t rd = buf ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (!buf || rd != (size_t)sz) {
        free(buf);
        if (errorRef) *errorRef = f32Err(256);
        return NULL;
    }
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)sz);
    free(buf);
    if (!data) {
        if (errorRef) *errorRef = f32Err(256);
        return NULL;
    }
    CFDictionaryRef dict = f32ParseBookmark(data);
    if (!dict) {
        CFRelease(data);
        if (errorRef) *errorRef = f32Err(256);
        return NULL;
    }
    CFRelease(dict);
    return data;
}

Boolean CFURLWriteBookmarkDataToFile(CFDataRef bookmarkRef, CFURLRef fileURL, CFURLBookmarkFileCreationOptions options, CFErrorRef *errorRef) {
    (void)options;
    if (errorRef) *errorRef = NULL;
    CFDictionaryRef dict = f32ParseBookmark(bookmarkRef);
    if (!dict || !fileURL) {
        if (dict) CFRelease(dict);
        if (errorRef) *errorRef = f32Err(512);
        return false;
    }
    long long suit = f32DictGetNum(dict, "suit", 0);
    CFRelease(dict);
    if (!suit) {
        if (errorRef) *errorRef = f32Err(512);
        return false;
    }
    char path[PATH_MAX] = "";
    if (!f32PathOfURL(fileURL, path, sizeof path)) {
        if (errorRef) *errorRef = f32Err(260);
        return false;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        if (errorRef) *errorRef = f32Err(260);
        return false;
    }
    const UInt8 *p = CFDataGetBytePtr(bookmarkRef);
    size_t n = (size_t)CFDataGetLength(bookmarkRef);
    Boolean ok = fwrite(p, 1, n, f) == n;
    if (fclose(f) != 0) ok = false;
    if (!ok && errorRef) *errorRef = f32Err(260);
    return ok;
}

static UInt16 f32AliasReadBE16(const UInt8 *p) {
    return (UInt16)(((UInt16)p[0] << 8) | (UInt16)p[1]);
}

static UInt32 f32AliasReadLE32(const UInt8 *p) {
    return (UInt32)p[0] | ((UInt32)p[1] << 8) |
           ((UInt32)p[2] << 16) | ((UInt32)p[3] << 24);
}

static Boolean f32AliasPathBytesPrintable(const UInt8 *p, size_t n) {
    if (!p || n == 0) return false;
    for (size_t i = 0; i < n; i++) {
        if (p[i] < 0x20 || p[i] == 0x7f) return false;
    }
    return true;
}

static Boolean f32ParseEdenAliasRecord(const UInt8 *raw, size_t len, char *path, size_t cap,
                                       long long *inoOut, int *isDirOut) {
    if (!raw || len < 56) return false;
    /* CoreServices EDAL: 56-byte header, path_len@12, node_id@24, is_directory@48. */
    if (f32AliasReadLE32(raw + 8) != 0x4544414CU) return false;
    UInt32 pathLen = f32AliasReadLE32(raw + 12);
    if (pathLen == 0 || (size_t)pathLen >= cap) return false;
    if ((size_t)56 + (size_t)pathLen + 1 > len) return false;
    if (raw[56 + pathLen] != '\0') return false;
    if (raw[56] != '/') return false;
    memcpy(path, raw + 56, pathLen);
    path[pathLen] = '\0';
    if (inoOut) *inoOut = (long long)f32AliasReadLE32(raw + 24);
    if (isDirOut) *isDirOut = raw[48] ? 1 : 0;
    return true;
}

static Boolean f32AppleAliasExtractPath(const UInt8 *raw, size_t len, char *path, size_t cap) {
    if (!raw || len < 8) return false;
    UInt32 recSize = f32AliasReadBE16(raw + 4);
    UInt32 version = f32AliasReadBE16(raw + 6);
    if (recSize < 8 || (size_t)recSize > len) return false;
    size_t fixed = 0;
    if (version == 2) fixed = 150;
    else if (version == 3) fixed = 58;
    else return false;
    if ((size_t)recSize < fixed) return false;

    char posixRel[PATH_MAX] = "";
    char mount[PATH_MAX] = "";
    char carbon[PATH_MAX] = "";
    Boolean havePosix = false, haveMount = false, haveCarbon = false, term = false;
    size_t pos = fixed;
    while (pos + 4 <= (size_t)recSize) {
        UInt16 tag = f32AliasReadBE16(raw + pos);
        UInt16 fieldLen = f32AliasReadBE16(raw + pos + 2);
        pos += 4;
        if (tag == 0xFFFF) {
            if (fieldLen != 0) return false;
            term = true;
            break;
        }
        if ((size_t)fieldLen > (size_t)recSize - pos) return false;
        const UInt8 *v = raw + pos;
        size_t adv = (size_t)fieldLen + ((fieldLen & 1) ? 1 : 0);
        if (adv > (size_t)recSize - pos) return false;
        pos += adv;
        if (tag == 0x0012) {
            if (fieldLen == 0 || fieldLen >= sizeof posixRel ||
                !f32AliasPathBytesPrintable(v, fieldLen))
                return false;
            memcpy(posixRel, v, fieldLen);
            posixRel[fieldLen] = '\0';
            havePosix = true;
        } else if (tag == 0x0013) {
            if (fieldLen == 0 || fieldLen >= sizeof mount ||
                !f32AliasPathBytesPrintable(v, fieldLen))
                return false;
            memcpy(mount, v, fieldLen);
            mount[fieldLen] = '\0';
            haveMount = true;
        } else if (tag == 0x0002) {
            if (fieldLen == 0 || fieldLen >= sizeof carbon ||
                !f32AliasPathBytesPrintable(v, fieldLen))
                return false;
            memcpy(carbon, v, fieldLen);
            carbon[fieldLen] = '\0';
            haveCarbon = true;
        }
    }
    if (!term || (!havePosix && !haveCarbon)) return false;

    char rel[PATH_MAX] = "";
    if (havePosix) {
        snprintf(rel, sizeof rel, "%s", posixRel);
    } else {
        char *colon = strchr(carbon, ':');
        if (!colon) return false;
        const char *src = colon + 1;
        size_t rl = 0;
        for (; *src && rl + 1 < sizeof rel; src++)
            rel[rl++] = (*src == ':') ? '/' : *src;
        rel[rl] = '\0';
    }
    const char *m = haveMount ? mount : "/";
    if (m[0] != '/') return false;
    size_t ml = strlen(m);
    while (ml > 1 && m[ml - 1] == '/') ml--;
    if (ml >= cap) return false;
    memcpy(path, m, ml);
    size_t out = ml;
    const char *r = rel;
    if (out == 1 && path[0] == '/') {
        while (*r == '/') r++;
    } else {
        if (out + 1 >= cap) return false;
        path[out++] = '/';
        while (*r == '/') r++;
    }
    size_t rl = strlen(r);
    if (out + rl >= cap) return false;
    memcpy(path + out, r, rl);
    path[out + rl] = '\0';
    return path[0] == '/' && path[1] != '\0';
}

static CFDataRef f32BookmarkFromResolvedAliasPath(const char *path, long long inoHint, int isDirHint) {
    if (!path || path[0] != '/') return NULL;
    struct stat st;
    long long dev = 0, ino = inoHint;
    Boolean isDir = isDirHint ? true : false;
    if (lstat(path, &st) == 0) {
        dev = (long long)st.st_dev;
        if (ino <= 0) ino = (long long)st.st_ino;
        isDir = S_ISDIR(st.st_mode) ? true : false;
    } else {
        char parent[PATH_MAX] = "";
        f32ParentDir(path, parent, sizeof parent);
        struct stat pst;
        if (stat(parent, &pst) == 0) dev = (long long)pst.st_dev;
        else if (stat("/", &pst) == 0) dev = (long long)pst.st_dev;
    }
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;
    f32DictSetStr(dict, "EDENBM", "F32-v1");
    f32DictSetNum(dict, "suit", 1);
    f32DictSetStr(dict, "kind", "file");
    f32DictSetStr(dict, "abs", path);
    f32DictSetNum(dict, "dev", dev);
    f32DictSetNum(dict, "ino", ino);
    f32DictSetNum(dict, "isdir", isDir ? 1 : 0);
    CFDataRef data = f32SerializeBookmark(dict);
    CFRelease(dict);
    return data;
}

CFDataRef CFURLCreateBookmarkDataFromAliasRecord(CFAllocatorRef allocatorRef, CFDataRef aliasRecordDataRef) {
    (void)allocatorRef;
    if (!aliasRecordDataRef || CFGetTypeID(aliasRecordDataRef) != CFDataGetTypeID()) return NULL;
    CFIndex len = CFDataGetLength(aliasRecordDataRef);
    const UInt8 *raw = CFDataGetBytePtr(aliasRecordDataRef);
    if (!raw || len <= 0) return NULL;
    char path[PATH_MAX] = "";
    long long ino = 0;
    int isDir = 0;
    if (f32ParseEdenAliasRecord(raw, (size_t)len, path, sizeof path, &ino, &isDir)) {
        return f32BookmarkFromResolvedAliasPath(path, ino, isDir);
    }
    if (f32AppleAliasExtractPath(raw, (size_t)len, path, sizeof path)) {
        return f32BookmarkFromResolvedAliasPath(path, 0, 0);
    }
    return NULL;
}

Boolean CFURLStartAccessingSecurityScopedResource(CFURLRef url) {
    if (!url) return false;
    char path[PATH_MAX] = "";
    return f32PathOfURL(url, path, sizeof path);
}

void CFURLStopAccessingSecurityScopedResource(CFURLRef url) {
    (void)url;
}

/* FSRef: opaque 80-byte struct (SDK: CarbonCore Files.h). Eden encodes a
   process-local digest of (dev, ino, canonical path); resolution is via the
   registry below, so cross-process FSRef bytes are not portable. */
static CFMutableDictionaryRef f32FSRefRegistry = NULL;
static pthread_mutex_t f32FSRefLock = PTHREAD_MUTEX_INITIALIZER;

static void f32FSRefDigest(const char *path, dev_t dev, ino_t ino, UInt8 out[16]) {
    UInt64 h1 = 1469598103934665603ULL;
    UInt64 h2 = 1099511628211ULL ^ 0x9e3779b97f4a7c15ULL;
    const UInt8 *p = (const UInt8 *)path;
    const UInt8 *end = p + strlen(path);
    UInt64 dv = (UInt64)dev;
    UInt64 iv = (UInt64)ino;
    for (int i = 0; i < 8; i++) {
        UInt8 b = (UInt8)(dv >> (8 * i));
        h1 = (h1 ^ b) * 1099511628211ULL;
        h2 = (h2 ^ b) * 14029467366897019727ULL;
    }
    for (int i = 0; i < 8; i++) {
        UInt8 b = (UInt8)(iv >> (8 * i));
        h1 = (h1 ^ b) * 1099511628211ULL;
        h2 = (h2 ^ b) * 14029467366897019727ULL;
    }
    while (p < end) {
        h1 = (h1 ^ *p) * 1099511628211ULL;
        h2 = (h2 ^ *p) * 14029467366897019727ULL;
        p++;
    }
    for (int i = 0; i < 8; i++) out[i] = (UInt8)(h1 >> (8 * i));
    for (int i = 0; i < 8; i++) out[8 + i] = (UInt8)(h2 >> (8 * i));
}

static void f32EncodeFSRef(const char *path, uint64_t dev, uint64_t ino, struct FSRef *fsRef) {
    UInt8 digest[16];
    f32FSRefDigest(path, (dev_t)dev, (ino_t)ino, digest);
    memset(fsRef, 0, sizeof *fsRef);
    memcpy(fsRef->hidden, "EDF32FS1", 8);
    memcpy(fsRef->hidden + 8, digest, 16);
    CFDataRef key = CFDataCreate(kCFAllocatorDefault, digest, 16);
    CFStringRef val = f32Str(path);
    if (key && val) {
        pthread_mutex_lock(&f32FSRefLock);
        if (!f32FSRefRegistry)
            f32FSRefRegistry = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (f32FSRefRegistry)
            CFDictionarySetValue(f32FSRefRegistry, key, val);
        pthread_mutex_unlock(&f32FSRefLock);
    }
    if (key) CFRelease(key);
    if (val) CFRelease(val);
}

/* Internal bridge used by CoreServices (FSPathMakeRef / FSFindFolder) so
   CoreServices and CoreFoundation share one FSRef representation/registry.
   Bytes 24..79 remain free for CoreServices' own flag bits. */
Boolean _CFURLGetFSRefFromPath(const char *path, uint64_t dev, uint64_t ino, struct FSRef *fsRef) {
    if (!path || path[0] == '\0' || !fsRef) return false;
    f32EncodeFSRef(path, dev, ino, fsRef);
    return true;
}

Boolean CFURLGetFSRef(CFURLRef url, struct FSRef *fsRef) {
    if (!url || !fsRef) return false;
    char path[PATH_MAX] = "";
    if (!f32PathOfURL(url, path, sizeof path)) return false;
    struct stat st;
    if (lstat(path, &st) != 0) return false;
    char canon[PATH_MAX] = "";
    const char *usePath = realpath(path, canon) ? canon : path;
    f32EncodeFSRef(usePath, (uint64_t)st.st_dev, (uint64_t)st.st_ino, fsRef);
    return true;
}

CFURLRef CFURLCreateFromFSRef(CFAllocatorRef allocator, const struct FSRef *fsRef) {
    if (!fsRef) return NULL;
    if (!allocator) allocator = kCFAllocatorDefault;
    if (memcmp(fsRef->hidden, "EDF32FS1", 8) != 0) return NULL;
    CFDataRef key = CFDataCreate(kCFAllocatorDefault, fsRef->hidden + 8, 16);
    if (!key) return NULL;
    CFStringRef retained = NULL;
    pthread_mutex_lock(&f32FSRefLock);
    if (f32FSRefRegistry) {
        CFTypeRef v = CFDictionaryGetValue(f32FSRefRegistry, key);
        if (v && CFGetTypeID(v) == CFStringGetTypeID())
            retained = (CFStringRef)CFRetain(v);
    }
    pthread_mutex_unlock(&f32FSRefLock);
    CFRelease(key);
    if (!retained) return NULL;
    char path[PATH_MAX] = "";
    Boolean ok = CFStringGetCString(retained, path, sizeof path, kCFStringEncodingUTF8);
    CFRelease(retained);
    if (!ok) return NULL;
    return f32URLFromPath(allocator, path);
}

#define F32_CPU_TYPE_X86 7
#define F32_CPU_TYPE_X86_64 0x01000007
#define F32_CPU_TYPE_ARM 12
#define F32_CPU_TYPE_ARM64 0x0100000C

Boolean CFBundleIsArchitectureLoadable(int arch) {
#if defined(__arm64__) || defined(__aarch64__)
    return arch == F32_CPU_TYPE_ARM64;
#elif defined(__x86_64__)
    return arch == F32_CPU_TYPE_X86_64;
#else
    (void)arch;
    return false;
#endif
}

static UInt32 f32Load32(const UInt8 *p, Boolean little_endian) {
    if (little_endian) {
        return (UInt32)p[0] | ((UInt32)p[1] << 8) |
               ((UInt32)p[2] << 16) | ((UInt32)p[3] << 24);
    }
    return ((UInt32)p[0] << 24) | ((UInt32)p[1] << 16) |
           ((UInt32)p[2] << 8) | (UInt32)p[3];
}

static Boolean f32MachOIsLoadable(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    struct stat st;
    if (fstat(fileno(f), &st) != 0 || st.st_size < 4) {
        fclose(f);
        return false;
    }
    UInt64 file_size = (UInt64)st.st_size;
    UInt8 magic[4];
    if (fread(magic, 1, 4, f) != 4) {
        fclose(f);
        return false;
    }
    Boolean ok = false;

    Boolean thin = false, little_endian = false;
    UInt64 header_size = 0;
    if (magic[0] == 0xfe && magic[1] == 0xed && magic[2] == 0xfa &&
        (magic[3] == 0xce || magic[3] == 0xcf)) {
        thin = true;
        little_endian = false;
        header_size = (magic[3] == 0xcf) ? 32 : 28;
    } else if ((magic[0] == 0xce || magic[0] == 0xcf) && magic[1] == 0xfa &&
               magic[2] == 0xed && magic[3] == 0xfe) {
        thin = true;
        little_endian = true;
        header_size = (magic[0] == 0xcf) ? 32 : 28;
    }
    if (thin) {
        if (file_size >= header_size) {
            UInt8 hdr[32];
            if (fseek(f, 0, SEEK_SET) == 0 && fread(hdr, 1, (size_t)header_size, f) == (size_t)header_size) {
                UInt32 cputype = f32Load32(hdr + 4, little_endian);
                ok = CFBundleIsArchitectureLoadable((int)cputype) ? true : false;
            }
        }
        fclose(f);
        return ok;
    }

    Boolean fat = false, fat64 = false;
    if (magic[0] == 0xca && magic[1] == 0xfe && magic[2] == 0xba && magic[3] == 0xbe) {
        fat = true; little_endian = false;
    } else if (magic[0] == 0xbe && magic[1] == 0xba && magic[2] == 0xfe && magic[3] == 0xca) {
        fat = true; little_endian = true;
    } else if (magic[0] == 0xca && magic[1] == 0xfe && magic[2] == 0xba && magic[3] == 0xbf) {
        fat = true; fat64 = true; little_endian = false;
    } else if (magic[0] == 0xbf && magic[1] == 0xba && magic[2] == 0xfe && magic[3] == 0xca) {
        fat = true; fat64 = true; little_endian = true;
    }
    if (fat) {
        UInt64 entry_size = fat64 ? 32 : 20;
        if (file_size >= 8) {
            UInt8 hdr[8];
            if (fseek(f, 0, SEEK_SET) == 0 && fread(hdr, 1, 8, f) == 8) {
                UInt32 nfat = f32Load32(hdr + 4, little_endian);
                UInt64 max_entries = (file_size - 8) / entry_size;
                for (UInt64 i = 0; i < nfat && i < max_entries; i++) {
                    UInt8 entry[32];
                    off_t off = (off_t)(8 + i * entry_size);
                    if (fseek(f, off, SEEK_SET) != 0 ||
                        fread(entry, 1, (size_t)entry_size, f) != (size_t)entry_size)
                        break;
                    UInt32 cputype = f32Load32(entry, little_endian);
                    if (CFBundleIsArchitectureLoadable((int)cputype)) {
                        ok = true;
                        break;
                    }
                }
            }
        }
    }
    fclose(f);
    return ok;
}

Boolean CFBundleIsExecutableLoadable(CFBundleRef bundle) {
    if (!bundle) return false;
    CFURLRef execURL = CFBundleCopyExecutableURL(bundle);
    if (execURL) {
        char path[PATH_MAX] = "";
        Boolean ok = f32PathOfURL(execURL, path, sizeof path) && f32MachOIsLoadable(path);
        CFRelease(execURL);
        if (ok) return true;
    }
    CFURLRef bundleURL = CFBundleCopyBundleURL(bundle);
    CFDictionaryRef info = CFBundleGetInfoDictionary(bundle);
    CFTypeRef exeName = info ? CFDictionaryGetValue(info, CFSTR("CFBundleExecutable")) : NULL;
    if (!bundleURL || !exeName || CFGetTypeID(exeName) != CFStringGetTypeID()) {
        if (bundleURL) CFRelease(bundleURL);
        return false;
    }
    char bpath[PATH_MAX] = "";
    char ename[512] = "";
    Boolean have = f32PathOfURL(bundleURL, bpath, sizeof bpath) && CFStringGetCString((CFStringRef)exeName, ename, sizeof ename, kCFStringEncodingUTF8);
    CFRelease(bundleURL);
    if (!have) return false;
    const char *layouts[] = { "/Contents/MacOS/", "/MacOS/", "/" };
    for (size_t i = 0; i < sizeof layouts / sizeof layouts[0]; i++) {
        char cand[PATH_MAX];
        snprintf(cand, sizeof cand, "%s%s%s", bpath, layouts[i], ename);
        if (f32MachOIsLoadable(cand)) return true;
    }
    return false;
}

Boolean CFBundleIsExecutableLoadableForURL(CFURLRef url) {
    if (!url) return false;
    CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, url);
    if (!bundle) return false;
    Boolean ok = CFBundleIsExecutableLoadable(bundle);
    CFRelease(bundle);
    return ok;
}

CFStringRef CFBundleCopyLocalizedStringForLocalizations(CFBundleRef bundle, CFStringRef key, CFStringRef value, CFStringRef tableName, CFArrayRef localizations) {
    if (!bundle) return value ? (CFStringRef)CFRetain(value) : f32Str("");
    CFStringRef chosen = NULL;
    CFURLRef bundleURL = CFBundleCopyBundleURL(bundle);
    CFArrayRef avail = bundleURL ? CFBundleCopyLocalizationsForURL(bundleURL) : NULL;
    if (bundleURL) CFRelease(bundleURL);
    if (localizations && avail) {
        CFIndex n = CFArrayGetCount(localizations);
        for (CFIndex i = 0; i < n && !chosen; i++) {
            CFTypeRef cand = CFArrayGetValueAtIndex(localizations, i);
            if (!cand || CFGetTypeID(cand) != CFStringGetTypeID()) continue;
            CFIndex m = CFArrayGetCount(avail);
            for (CFIndex j = 0; j < m; j++) {
                CFTypeRef a = CFArrayGetValueAtIndex(avail, j);
                if (a && CFGetTypeID(a) == CFStringGetTypeID() && CFStringCompare((CFStringRef)a, (CFStringRef)cand, 0) == kCFCompareEqualTo) {
                    chosen = (CFStringRef)cand;
                    break;
                }
            }
        }
    }
    if (avail) CFRelease(avail);
    if (!chosen) chosen = CFBundleGetDevelopmentRegion(bundle);
    return CFBundleCopyLocalizedStringForLocalization(bundle, key, value, tableName, chosen);
}

CFBundleRefNum CFBundleOpenBundleResourceMap(CFBundleRef bundle) {
    (void)bundle;
    return -1;
}

SInt32 CFBundleOpenBundleResourceFiles(CFBundleRef bundle, CFBundleRefNum *refNum, CFBundleRefNum *localizedRefNum) {
    (void)bundle;
    if (refNum) *refNum = -1;
    if (localizedRefNum) *localizedRefNum = -1;
    return -193;
}

void CFBundleCloseBundleResourceMap(CFBundleRef bundle, CFBundleRefNum refNum) {
    (void)bundle;
    (void)refNum;
}
