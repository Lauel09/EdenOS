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

#define COND_RETAIN(o) (o ? CFRetain(o) : o)

struct __CFURLEnumerator {
    CFRuntimeBase _cfBase;
    CFAllocatorRef _alloc;
    CFURLRef _rootURL;
    CFArrayRef _propertyKeys;
    CFURLEnumeratorOptions _options;
    Boolean _mountedVolume;
    Boolean _skipDir;
    Boolean _errorReturned;
    int _openErrno;
    CFIndex _level;
    DIR* _dirp;
    struct dirent _entry;
    CFStringRef _path;
};

static CFTypeID __kCFURLEnumeratorTypeID = _kCFRuntimeNotATypeID;

static void __CFURLEnumeratorDeallocate(CFTypeRef cf) {
    struct __CFURLEnumerator* ref = (struct __CFURLEnumerator*)cf;
    if (ref->_dirp) closedir(ref->_dirp);
    if (ref->_rootURL) CFRelease(ref->_rootURL);
    if (ref->_propertyKeys) CFRelease(ref->_propertyKeys);
    if (ref->_path) CFRelease(ref->_path);
    if (ref->_alloc) CFRelease(ref->_alloc);
}

static const CFRuntimeClass __CFURLEnumeratorClass = {
    0,
    "CFURLEnumerator",
    NULL,      // init
    NULL,      // copy
    __CFURLEnumeratorDeallocate,
    NULL,      // equal
    NULL,      // hash
    NULL,      // copyFormattingDescription
    NULL       // copyDescription
};

extern CFTypeID
CFURLEnumeratorGetTypeID()
{
    static dispatch_once_t initOnce;
    dispatch_once(&initOnce, ^{ __kCFURLEnumeratorTypeID = _CFRuntimeRegisterClass(&__CFURLEnumeratorClass); });
    return __kCFURLEnumeratorTypeID;
}

extern CFURLEnumeratorRef
CFURLEnumeratorCreateForDirectoryURL(CFAllocatorRef alloc,
                                     CFURLRef directoryURL,
                                     CFURLEnumeratorOptions option,
                                     CFArrayRef propertyKeys)
{
    struct __CFURLEnumerator* ref
        = (struct __CFURLEnumerator*)_CFRuntimeCreateInstance(alloc,
                              CFURLEnumeratorGetTypeID(),
                              sizeof(struct __CFURLEnumerator) - sizeof(CFRuntimeBase),
                              NULL);
    if (!ref)
        return NULL;

    CFStringRef path = CFURLCopyFileSystemPath(directoryURL,
                                               kCFURLPOSIXPathStyle);

    ref->_alloc = COND_RETAIN(alloc);
    ref->_options = option;
    ref->_propertyKeys = COND_RETAIN(propertyKeys);
    ref->_rootURL = COND_RETAIN(directoryURL);
    ref->_mountedVolume = false;
    ref->_skipDir = false;
    ref->_errorReturned = false;
    ref->_openErrno = 0;
    ref->_level = 1;
    memset(&ref->_entry, 0, sizeof(ref->_entry));

    ref->_dirp = NULL;
    if (path) {
        char pathbuf[PATH_MAX];
        CFStringGetCString(path, pathbuf, PATH_MAX - 1, kCFStringEncodingUTF8);
        ref->_path = path;
        ref->_dirp = opendir(pathbuf);
        if (!ref->_dirp)
            ref->_openErrno = errno;
    }
    
    return (CFURLEnumeratorRef)ref;
}

extern CFURLEnumeratorRef
CFURLEnumeratorCreateForMountedVolumes(CFAllocatorRef alloc,
                                       CFURLEnumeratorOptions option,
                                       CFArrayRef propertyKeys)
{
    /* I'm not sure how this really works, but iterating /Volumes
     * seems reasonable for now.
     */
    CFURLRef dirURL;
    struct __CFURLEnumerator* ref;

    const char* path = "/Volumes";
    const int pathlen = strlen(path);
    
    dirURL = CFURLCreateFromFileSystemRepresentation(alloc,
                                                     path,
                                                     pathlen,
                                                     true /* isDir */);
    if (!dirURL)
        return NULL;

    ref = CFURLEnumeratorCreateForDirectoryURL(alloc,
                                               dirURL,
                                               option,
                                               propertyKeys);
    CFRelease(dirURL);
    if (!ref)
        return NULL;
    ref->_mountedVolume = true;
    
    return (CFURLEnumeratorRef)ref;
}

extern CFIndex
CFURLEnumeratorGetDescendentLevel(CFURLEnumeratorRef enumerator)
{
    return enumerator->_level;
}

extern void
CFURLEnumeratorSkipDescendents(CFURLEnumeratorRef enumerator)
{
    if ((enumerator->_entry.d_type != DT_DIR) ||
        !(enumerator->_options & kCFURLEnumeratorDescendRecursively))
        return;
    struct __CFURLEnumerator* ref = (struct __CFURLEnumerator*)enumerator;
    ref->_skipDir = true;
}

extern CFURLEnumeratorResult
CFURLEnumeratorGetNextURL(CFURLEnumeratorRef enumerator,
                          CFURLRef* url,
                          CFErrorRef* error)
{
    CFMutableStringRef path;
    struct __CFURLEnumerator* ref = (struct __CFURLEnumerator*)enumerator;

    /* We descend if we last returned a directory and have not been 
     * told to skip it since the last call to this function
     */
    if (enumerator->_entry.d_name[0] != 0
        && enumerator->_entry.d_type == DT_DIR
        && (enumerator->_options & kCFURLEnumeratorDescendRecursively)
        && !enumerator->_skipDir) {
        ref->_skipDir = false;

        path = CFStringCreateMutableCopy(enumerator->_alloc,
                                         PATH_MAX,
                                         enumerator->_path);
        CFStringAppendCString(path, "/", kCFStringEncodingUTF8);
        CFStringAppendCString(path,
                              enumerator->_entry.d_name,
                              kCFStringEncodingUTF8);
        char pathbuf[PATH_MAX];
        CFStringGetCString(path, pathbuf, PATH_MAX - 1, kCFStringEncodingUTF8);
        CFRelease(path);
        CFURLRef subdirURL
            = CFURLCreateFromFileSystemRepresentation(enumerator->_alloc,
                                                      pathbuf,
                                                      strlen(pathbuf),
                                                      true /* isDir */);
        if (url)
            *url = subdirURL;

        struct __CFURLEnumerator* subdir
            = CFURLEnumeratorCreateForDirectoryURL(enumerator->_alloc,
                                                   subdirURL,
                                                   enumerator->_options,
                                                   enumerator->_propertyKeys);
        subdir->_level++;
        return CFURLEnumeratorGetNextURL((CFURLEnumeratorRef)subdir,
                                         url,
                                         error);
    }
    
    if (!enumerator->_dirp) {
        /* macOS reports an open failure once, then ends the enumeration. */
        if (ref->_errorReturned)
            return kCFURLEnumeratorEnd;
        ref->_errorReturned = true;
        if (error) {
            CFIndex code = 256; /* NSFileReadUnknownError */
            if (ref->_openErrno == ENOENT)
                code = 260; /* NSFileReadNoSuchFileError */
            else if (ref->_openErrno == EACCES || ref->_openErrno == EPERM)
                code = 257; /* NSFileReadNoPermissionError */
            *error = CFErrorCreate(ref->_alloc, kCFErrorDomainCocoa, code, NULL);
        }
        return kCFURLEnumeratorError;
    }

    struct dirent *d;
    do {
        d = readdir(enumerator->_dirp);
        if (!d)
            return kCFURLEnumeratorEnd;
    } while (d->d_name[0] == '.'
             && (d->d_name[1] == 0 || (d->d_name[1] == '.' && d->d_name[2] == 0)));

    memcpy(&enumerator->_entry, d, sizeof(struct dirent));

    path = CFStringCreateMutableCopy(enumerator->_alloc,
                                     PATH_MAX,
                                     enumerator->_path);
    CFStringAppendCString(path, "/", kCFStringEncodingUTF8);
    CFStringAppendCString(path,
                          enumerator->_entry.d_name,
                          kCFStringEncodingUTF8);    
    
    if (url) {
        char pathbuf[PATH_MAX];
        CFStringGetCString(path, pathbuf, PATH_MAX - 1, kCFStringEncodingUTF8);
        *url = CFURLCreateFromFileSystemRepresentation(enumerator->_alloc,
                                                       pathbuf,
                                                       strlen(pathbuf),
                                                       d->d_type == DT_DIR);
    }
    CFRelease(path);
    return kCFURLEnumeratorSuccess;
}

/* deprecated from macOS 10.7 */
extern Boolean
CFURLEnumeratorGetSourceDidChange(CFURLEnumeratorRef enumerator)
{
    (void)enumerator;
    return false;
}
