/*
 * CFURLEnumerator.c - an implementation of the CFURLEnumerator* APIs
 *
 * Copyright (C) 2026 Zoe Knox <zoe@pixin.net>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include "CFURLEnumerator.h"
#include "CFInternal.h"
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define COND_RETAIN(o) (o ? CFRetain(o) : o)

struct __CFURLEnumFrame {
    DIR *dirp;
    char *path;
    CFIndex level;
    struct __CFURLEnumFrame *parent;
};

struct __CFURLEnumerator {
    CFRuntimeBase _cfBase;
    CFAllocatorRef _alloc;
    CFURLRef _rootURL;
    CFArrayRef _propertyKeys;
    CFURLEnumeratorOptions _options;
    Boolean _mountedVolume;
    Boolean _skipDir;
    Boolean _lastWasDir;
    Boolean _rootOpenFailed;
    int _rootOpenErrno;
    CFIndex _level;
    struct __CFURLEnumFrame *_top;
    char *_pendingDirPath;
    CFURLRef _currentURL;
};

static CFTypeID __kCFURLEnumeratorTypeID = _kCFRuntimeNotATypeID;

static void __CFURLEnumPopFrame(struct __CFURLEnumerator *ref) {
    struct __CFURLEnumFrame *f = ref->_top;
    if (!f)
        return;
    ref->_top = f->parent;
    if (f->dirp)
        closedir(f->dirp);
    free(f->path);
    free(f);
}

static Boolean __CFURLEnumPushFrame(struct __CFURLEnumerator *ref,
                                    const char *path,
                                    CFIndex level) {
    DIR *dirp = opendir(path);
    if (!dirp)
        return false;
    struct __CFURLEnumFrame *f = calloc(1, sizeof(*f));
    if (!f) {
        closedir(dirp);
        return false;
    }
    f->path = strdup(path);
    if (!f->path) {
        closedir(dirp);
        free(f);
        return false;
    }
    f->dirp = dirp;
    f->level = level;
    f->parent = ref->_top;
    ref->_top = f;
    return true;
}

static void __CFURLEnumeratorDeallocate(CFTypeRef cf) {
    struct __CFURLEnumerator *ref = (struct __CFURLEnumerator *)cf;
    while (ref->_top)
        __CFURLEnumPopFrame(ref);
    free(ref->_pendingDirPath);
    ref->_pendingDirPath = NULL;
    if (ref->_currentURL)
        CFRelease(ref->_currentURL);
    if (ref->_rootURL)
        CFRelease(ref->_rootURL);
    if (ref->_propertyKeys)
        CFRelease(ref->_propertyKeys);
    if (ref->_alloc)
        CFRelease(ref->_alloc);
}

static const CFRuntimeClass __CFURLEnumeratorClass = {
    0,
    "CFURLEnumerator",
    NULL, // init
    NULL, // copy
    __CFURLEnumeratorDeallocate,
    NULL, // equal
    NULL, // hash
    NULL, // copyFormattingDescription
    NULL  // copyDescription
};

extern CFTypeID
CFURLEnumeratorGetTypeID(void)
{
    static dispatch_once_t initOnce;
    dispatch_once(&initOnce, ^{
        __kCFURLEnumeratorTypeID = _CFRuntimeRegisterClass(&__CFURLEnumeratorClass);
    });
    return __kCFURLEnumeratorTypeID;
}

extern CFURLEnumeratorRef
CFURLEnumeratorCreateForDirectoryURL(CFAllocatorRef alloc,
                                     CFURLRef directoryURL,
                                     CFURLEnumeratorOptions option,
                                     CFArrayRef propertyKeys)
{
    struct __CFURLEnumerator *ref =
        (struct __CFURLEnumerator *)_CFRuntimeCreateInstance(
            alloc,
            CFURLEnumeratorGetTypeID(),
            sizeof(struct __CFURLEnumerator) - sizeof(CFRuntimeBase),
            NULL);
    if (!ref)
        return NULL;

    ref->_alloc = COND_RETAIN(alloc);
    ref->_options = option;
    ref->_propertyKeys = COND_RETAIN(propertyKeys);
    ref->_rootURL = COND_RETAIN(directoryURL);
    ref->_mountedVolume = false;
    ref->_skipDir = false;
    ref->_lastWasDir = false;
    ref->_rootOpenFailed = true;
    ref->_rootOpenErrno = ENOENT;
    ref->_level = 1;
    ref->_top = NULL;
    ref->_pendingDirPath = NULL;
    ref->_currentURL = NULL;

    if (directoryURL) {
        char pathbuf[PATH_MAX];
        if (CFURLGetFileSystemRepresentation(directoryURL, true,
                                             (UInt8 *)pathbuf, sizeof(pathbuf))) {
            errno = 0;
            if (__CFURLEnumPushFrame(ref, pathbuf, 1)) {
                ref->_rootOpenFailed = false;
                ref->_rootOpenErrno = 0;
            } else {
                ref->_rootOpenErrno = errno ? errno : ENOENT;
            }
        }
    }

    return (CFURLEnumeratorRef)ref;
}

extern CFURLEnumeratorRef
CFURLEnumeratorCreateForMountedVolumes(CFAllocatorRef alloc,
                                       CFURLEnumeratorOptions option,
                                       CFArrayRef propertyKeys)
{
    CFURLRef dirURL;
    struct __CFURLEnumerator *ref;

    const char *path = "/Volumes";
    const CFIndex pathlen = (CFIndex)strlen(path);

    dirURL = CFURLCreateFromFileSystemRepresentation(alloc,
                                                     (const UInt8 *)path,
                                                     pathlen,
                                                     true /* isDir */);
    if (!dirURL)
        return NULL;

    ref = (struct __CFURLEnumerator *)CFURLEnumeratorCreateForDirectoryURL(
        alloc, dirURL, option, propertyKeys);
    CFRelease(dirURL);
    if (!ref)
        return NULL;
    ref->_mountedVolume = true;

    return (CFURLEnumeratorRef)ref;
}

extern CFIndex
CFURLEnumeratorGetDescendentLevel(CFURLEnumeratorRef enumerator)
{
    if (!enumerator)
        return 0;
    return enumerator->_level;
}

extern void
CFURLEnumeratorSkipDescendents(CFURLEnumeratorRef enumerator)
{
    if (!enumerator)
        return;
    struct __CFURLEnumerator *ref = (struct __CFURLEnumerator *)enumerator;
    if (!ref->_lastWasDir ||
        !(ref->_options & kCFURLEnumeratorDescendRecursively))
        return;
    ref->_skipDir = true;
}

extern CFURLEnumeratorResult
CFURLEnumeratorGetNextURL(CFURLEnumeratorRef enumerator,
                          CFURLRef *url,
                          CFErrorRef *error)
{
    if (url)
        *url = NULL;
    if (error)
        *error = NULL;
    if (!enumerator)
        return kCFURLEnumeratorEnd;

    struct __CFURLEnumerator *ref = (struct __CFURLEnumerator *)enumerator;

    if (ref->_currentURL) {
        CFRelease(ref->_currentURL);
        ref->_currentURL = NULL;
    }

    if (ref->_pendingDirPath) {
        char *sub = ref->_pendingDirPath;
        Boolean skip = ref->_skipDir;
        ref->_pendingDirPath = NULL;
        ref->_skipDir = false;
        ref->_lastWasDir = false;
        if (!skip && (ref->_options & kCFURLEnumeratorDescendRecursively)) {
            CFIndex nextLevel = ref->_top ? (ref->_top->level + 1) : 1;
            (void)__CFURLEnumPushFrame(ref, sub, nextLevel);
        }
        free(sub);
    }

    if (ref->_rootOpenFailed) {
        ref->_rootOpenFailed = false;
        if (error) {
            *error = CFErrorCreate(ref->_alloc, kCFErrorDomainPOSIX,
                                   ref->_rootOpenErrno ? ref->_rootOpenErrno : ENOENT,
                                   NULL);
        }
        return kCFURLEnumeratorError;
    }

    while (ref->_top) {
        struct dirent *d = readdir(ref->_top->dirp);
        if (!d) {
            __CFURLEnumPopFrame(ref);
            continue;
        }
        if (d->d_name[0] == '.' &&
            (d->d_name[1] == '\0' ||
             (d->d_name[1] == '.' && d->d_name[2] == '\0'))) {
            continue;
        }
        if ((ref->_options & kCFURLEnumeratorSkipInvisibles) &&
            d->d_name[0] == '.') {
            continue;
        }

        const char *base = ref->_top->path;
        size_t baseLen = strlen(base);
        size_t nameLen = strlen(d->d_name);
        Boolean needSlash = (baseLen == 0 || base[baseLen - 1] != '/');
        size_t fullLen = baseLen + (needSlash ? 1 : 0) + nameLen;
        char *fullPath = malloc(fullLen + 1);
        if (!fullPath)
            return kCFURLEnumeratorError;
        memcpy(fullPath, base, baseLen);
        size_t pos = baseLen;
        if (needSlash)
            fullPath[pos++] = '/';
        memcpy(fullPath + pos, d->d_name, nameLen + 1);

        Boolean isDir = false;
        if (d->d_type == DT_DIR) {
            isDir = true;
        } else if (d->d_type == DT_UNKNOWN) {
            struct stat st;
            if (lstat(fullPath, &st) == 0 && S_ISDIR(st.st_mode))
                isDir = true;
        }

        ref->_level = ref->_top->level;
        ref->_lastWasDir = isDir;
        ref->_skipDir = false;
        if (isDir && (ref->_options & kCFURLEnumeratorDescendRecursively)) {
            ref->_pendingDirPath = strdup(fullPath);
        }

        CFURLRef nextURL = CFURLCreateFromFileSystemRepresentation(
            ref->_alloc, (const UInt8 *)fullPath, (CFIndex)fullLen, isDir);
        free(fullPath);
        if (!nextURL)
            return kCFURLEnumeratorError;

        ref->_currentURL = nextURL;
        if (url)
            *url = nextURL;
        return kCFURLEnumeratorSuccess;
    }

    return kCFURLEnumeratorEnd;
}

/* deprecated from macOS 10.7 */
extern Boolean
CFURLEnumeratorGetSourceDidChange(CFURLEnumeratorRef enumerator)
{
    (void)enumerator;
    return false;
}
