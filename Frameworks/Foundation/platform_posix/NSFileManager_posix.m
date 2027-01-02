/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#ifdef PLATFORM_IS_POSIX
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSThread-Private.h>
#import <Foundation/NSRaiseException.h>
#import <Foundation/NSPlatform_posix.h>

#import "NSFileManager_posix.h"
#import "../NSString/NSString_cString.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/param.h>
#include <sys/mount.h>
#include <unistd.h>
#include <fcntl.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <utime.h>
#include <sys/time.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/xattr.h>

extern int clonefile(const char *, const char *, uint32_t) __attribute__((weak_import));
extern int copyfile(const char *, const char *, void *, uint32_t) __attribute__((weak_import));

#ifndef COPYFILE_ALL
#define COPYFILE_ALL ((1U << 0) | (1U << 1) | (1U << 2) | (1U << 3))
#endif
#ifndef COPYFILE_RECURSIVE
#define COPYFILE_RECURSIVE (1U << 15)
#endif

static NSError *NSFileManagerErrorForErrno(int err, BOOL writing);

static void NSFileManagerCopyXattrs(const char *src, const char *dst) {
    ssize_t listSize = listxattr(src, NULL, 0, XATTR_NOFOLLOW);
    if (listSize <= 0)
        return;
    char *names = (char *)malloc((size_t)listSize);
    if (names == NULL)
        return;
    ssize_t got = listxattr(src, names, (size_t)listSize, XATTR_NOFOLLOW);
    if (got > 0) {
        const char *p = names;
        const char *end = names + got;
        while (p < end) {
            size_t nlen = strlen(p);
            if (nlen > 0) {
                ssize_t vlen = getxattr(src, p, NULL, 0, 0, XATTR_NOFOLLOW);
                if (vlen >= 0) {
                    void *vbuf = (vlen > 0) ? malloc((size_t)vlen) : NULL;
                    if (vlen == 0 || vbuf != NULL) {
                        ssize_t rgot = getxattr(src, p, vbuf, (size_t)vlen, 0, XATTR_NOFOLLOW);
                        if (rgot >= 0)
                            (void)setxattr(dst, p, vbuf, (size_t)rgot, 0, XATTR_NOFOLLOW);
                    }
                    free(vbuf);
                }
            }
            p += nlen + 1;
        }
    }
    free(names);
}

static void NSFileManagerCollectSubpaths(NSFileManager *manager, NSString *path, NSString *base, NSMutableArray *result) {
    NSArray *names = [manager directoryContentsAtPath:path];
    NSUInteger i, count = [names count];

    for (i = 0; i < count; i++) {
        NSString *name = [names objectAtIndex:i];
        NSString *relative = [base stringByAppendingPathComponent:name];
        NSString *full = [path stringByAppendingPathComponent:name];
        struct stat statBuf;

        [result addObject:relative];
        if (lstat([full fileSystemRepresentation], &statBuf) == 0 && S_ISDIR(statBuf.st_mode))
            NSFileManagerCollectSubpaths(manager, full, relative, result);
    }
}

@implementation NSFileManager(posix)

+allocWithZone:(NSZone *)zone {
   if (self == [NSFileManager class])
      return NSAllocateObject([NSFileManager_posix class], 0, zone);
   return NSAllocateObject(self, 0, zone);
}

@end

@implementation NSFileManager_posix

-(BOOL)createFileAtPath:(NSString *)path contents:(NSData *)data
             attributes:(NSDictionary *)attributes {
    BOOL result = [[NSPlatform currentPlatform] writeContentsOfFile:path bytes:[data bytes] length:[data length] options:NSAtomicWrite error:NULL];

    if (result && attributes != nil)
        result = [self setAttributes:attributes ofItemAtPath:path error:NULL];
    return result;
}

-(NSArray *)directoryContentsAtPath:(NSString *)path {
    return [self contentsOfDirectoryAtPath:path error:NULL];
}

-(NSArray *)contentsOfDirectoryAtPath:(NSString *)path error:(NSError **)error
{
    NSMutableArray *result=nil;
    DIR *dirp = NULL;
    struct dirent *dire;

    if(path == nil) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, NO);
        return nil;
    }

    dirp = opendir([path fileSystemRepresentation]);
    
    if (dirp == NULL) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(errno, NO);
        return nil;
    }

    result=[NSMutableArray array];

    while ((dire = readdir(dirp))){
	 if(strcmp(".",dire->d_name)==0)
	  continue;
	 if(strcmp("..",dire->d_name)==0)
	  continue;
     [result addObject:[NSString stringWithCString:dire->d_name]];
    }

    closedir(dirp);
    
    return result;
}

-(NSArray *)contentsOfDirectoryAtURL:(NSURL *)url includingPropertiesForKeys:(NSArray *)keys options:(NSDirectoryEnumerationOptions)mask error:(NSError **)error {
    if (url == nil) {
        if (error != NULL)
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadNoSuchFileError userInfo:nil];
        return nil;
    }
    if (![url isFileURL]) {
        if (error != NULL)
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnsupportedSchemeError userInfo:nil];
        return nil;
    }

    NSString *path = [url path];
    NSArray *names = [self contentsOfDirectoryAtPath:path error:error];
    NSMutableArray *result;
    NSUInteger i, count;

    if (names == nil)
        return nil;

    NSURL *baseDirURL = nil;
    if (mask & NSDirectoryEnumerationProducesRelativePathURLs)
        baseDirURL = [NSURL fileURLWithPath:path isDirectory:YES];

    result = [NSMutableArray array];
    count = [names count];
    for (i = 0; i < count; i++) {
        NSString *name = [names objectAtIndex:i];
        NSString *fullPath = [path stringByAppendingPathComponent:name];
        const char *cpath = [fullPath fileSystemRepresentation];
        struct stat lst;
        BOOL hasStat = (cpath != NULL && lstat(cpath, &lst) == 0);
        BOOL isDirectory = NO;

        if (mask & NSDirectoryEnumerationSkipsHiddenFiles) {
            if ([name hasPrefix:@"."])
                continue;
#ifdef UF_HIDDEN
            if (hasStat && (lst.st_flags & UF_HIDDEN))
                continue;
#endif
        }

        if (hasStat) {
            if (S_ISDIR(lst.st_mode)) {
                isDirectory = YES;
            } else if (S_ISLNK(lst.st_mode)) {
                struct stat st;
                if (stat(cpath, &st) == 0 && S_ISDIR(st.st_mode))
                    isDirectory = YES;
            }
        }

        NSURL *entryURL = nil;
        if (baseDirURL != nil) {
            NSString *encoded = [name stringByAddingPercentEscapesUsingEncoding:NSUTF8StringEncoding];
            if (encoded == nil)
                encoded = name;
            if (isDirectory)
                encoded = [encoded stringByAppendingString:@"/"];
            entryURL = [NSURL URLWithString:encoded relativeToURL:baseDirURL];
        }
        if (entryURL == nil)
            entryURL = [NSURL fileURLWithPath:fullPath isDirectory:isDirectory];

        if ([keys count] > 0)
            [entryURL resourceValuesForKeys:keys error:NULL];

        [result addObject:entryURL];
    }
    return result;
}


-(BOOL)createDirectoryAtPath:(NSString *)path attributes:(NSDictionary *)attributes {
    // you can set all these, but we don't respect 'em all yet
    //NSDate *date = [attributes objectForKey:NSFileModificationDate];
    //NSString *owner = [attributes objectForKey:NSFileOwnerAccountName];
    //NSString *group = [attributes objectForKey:NSFileGroupOwnerAccountName];
    int mode = [[attributes objectForKey:NSFilePosixPermissions] intValue];

    if (mode == 0)
        mode = FOUNDATION_DIR_MODE;

    return (mkdir([path fileSystemRepresentation], mode) == 0);
}

-(BOOL)fileExistsAtPath:(NSString *)path isDirectory:(BOOL *)isDirectory {
    struct stat buf;

    if(stat([path fileSystemRepresentation],&buf)<0)
        return NO;

    if(isDirectory!=NULL)
     *isDirectory=S_ISDIR(buf.st_mode);

    return YES;
}

// we dont want to use fileExists... because it chases links
-(BOOL)_isDirectory:(NSString *)path {
    struct stat buf;

    if(lstat([path fileSystemRepresentation],&buf)<0)
        return NO;

    if (buf.st_mode & S_IFDIR && !(buf.st_mode & S_IFLNK))
        return YES;

    return NO;
}

-(BOOL)_errorHandler:handler src:(NSString *)src dest:(NSString *)dest operation:(NSString *)op {
    if ([handler respondsToSelector:@selector(fileManager:shouldProceedAfterError:)]) {
        NSDictionary *errorInfo = [NSDictionary dictionaryWithObjectsAndKeys:
            src, @"Path",
            [NSString stringWithFormat:@"%@: %s", op, strerror(errno)], @"Error",
            dest, @"ToPath",
            nil];

        if ([handler fileManager:self shouldProceedAfterError:errorInfo])
            return YES;
    }

    return NO;
}

static NSError *NSFileManagerErrorForErrno(int err, BOOL writing) {
    NSInteger code = writing ? NSFileWriteUnknownError : NSFileReadUnknownError;

    switch (err) {
        case ENOENT:
            code = writing ? NSFileNoSuchFileError : NSFileReadNoSuchFileError;
            break;
        case EACCES:
        case EPERM:
            code = writing ? NSFileWriteNoPermissionError : NSFileReadNoPermissionError;
            break;
        case ENOSPC:
            code = NSFileWriteOutOfSpaceError;
            break;
        case EEXIST:
            code = NSFileWriteFileExistsError;
            break;
        default:
            break;
    }
    return [NSError errorWithDomain:NSCocoaErrorDomain code:code
        userInfo:[NSDictionary dictionaryWithObject:
            [NSString stringWithCString:strerror(err)] forKey:NSLocalizedDescriptionKey]];
}

- (BOOL)removeItemAtPath:(NSString *)path error:(NSError **)error {
    if([path isEqualToString:@"."] || [path isEqualToString:@".."])
        NSRaiseException(NSInvalidArgumentException, self, _cmd, @"%@: invalid path", path);

    if(![self _isDirectory:path]){
        if(remove([path fileSystemRepresentation]) == -1) {
            if(error!=NULL)
				*error=NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
    }
    else{
        NSArray *contents=[self directoryContentsAtPath:path];
        NSInteger i,count=[contents count];
        
        for(i=0;i<count;i++){
            NSString *name = [contents objectAtIndex:i];
            NSString *fullPath;
            
            if([name isEqualToString:@"."] || [name isEqualToString:@".."])
                continue;
            
            fullPath=[path stringByAppendingPathComponent:name];
            if(![self removeItemAtPath:fullPath error:error])
                return NO;
        }
        
        if(rmdir([path fileSystemRepresentation]) == -1) {
            if(error!=NULL)
				*error=NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
    }
    return YES;
}

-(BOOL)removeFileAtPath:(NSString *)path handler:handler {
    NSError *error = nil;
    
    if ([handler respondsToSelector:@selector(fileManager:willProcessPath:)])
        [handler fileManager:self willProcessPath:path];

    if ([self removeItemAtPath:path error:&error] == NO) {
        if (handler != nil) {
            [self _errorHandler:handler src:path dest:@"" operation:[error description]];
        }
        return NO;
    }
    
    return YES;
}


-(BOOL)movePath:(NSString *)src toPath:(NSString *)dest handler:handler {
    NSError *error = nil;
    
    if ([handler respondsToSelector:@selector(fileManager:willProcessPath:)])
        [handler fileManager:self willProcessPath:src];

    if ([self moveItemAtPath:src toPath:dest error:&error] == NO) {
        if (handler != nil) {
            [self _errorHandler:handler src:src dest:dest operation:[error description]];
        }
        return NO;
    }
    
    return YES;
}

- (BOOL)moveItemAtPath:(NSString *)srcPath toPath:(NSString *)dstPath error:(NSError **)error
{
    if (srcPath == nil || dstPath == nil) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, YES);
        return NO;
    }

    const char *src = [srcPath fileSystemRepresentation];
    const char *dst = [dstPath fileSystemRepresentation];
    struct stat srcStat;
    if (src == NULL || lstat(src, &srcStat) != 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(src == NULL ? ENOENT : errno, YES);
        return NO;
    }
    if (dst == NULL) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(EINVAL, YES);
        return NO;
    }

    int rc = -1;
#ifdef RENAME_EXCL
    rc = renamex_np(src, dst, RENAME_EXCL);
    if (rc != 0 && (errno == ENOTSUP || errno == ENOSYS)) {
        struct stat dstStat;
        if (lstat(dst, &dstStat) == 0) {
            errno = EEXIST;
            rc = -1;
        } else {
            rc = rename(src, dst);
        }
    }
#else
    {
        struct stat dstStat;
        if (lstat(dst, &dstStat) == 0) {
            errno = EEXIST;
            rc = -1;
        } else {
            rc = rename(src, dst);
        }
    }
#endif
    if (rc == 0)
        return YES;

    if (errno != EXDEV) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(errno, YES);
        return NO;
    }

    if ([self copyItemAtPath:srcPath toPath:dstPath error:error] == NO) {
        [self removeItemAtPath:dstPath error:NULL];
        return NO;
    }

    return [self removeItemAtPath:srcPath error:error];
}

- (BOOL)trashItemAtURL:(NSURL *)url resultingItemURL:(NSURL **)outResultingURL error:(NSError **)error
{
    if (outResultingURL != NULL)
        *outResultingURL = nil;
    if (url == nil || ![url isFileURL]) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(EINVAL, NO);
        return NO;
    }
    NSString *srcPath = [url path];
    if (srcPath == nil || [srcPath length] == 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, NO);
        return NO;
    }

    const char *home = getenv("HOME");
    if (home == NULL || home[0] == '\0')
        home = "/var/root";
    NSString *trashDir = [[NSString stringWithUTF8String:home] stringByAppendingPathComponent:@".Trash"];
    if (![self createDirectoryAtPath:trashDir
         withIntermediateDirectories:YES
                          attributes:@{NSFilePosixPermissions : @(0700)}
                               error:error]) {
        return NO;
    }

    /* No-op if the item is already directly inside ~/.Trash. */
    char rparent[PATH_MAX], rtrash[PATH_MAX];
    NSString *parentDir = [srcPath stringByDeletingLastPathComponent];
    if (realpath([parentDir fileSystemRepresentation], rparent) != NULL &&
        realpath([trashDir fileSystemRepresentation], rtrash) != NULL &&
        strcmp(rparent, rtrash) == 0) {
        if (outResultingURL != NULL)
            *outResultingURL = url;
        return YES;
    }

    NSString *baseName = [srcPath lastPathComponent];
    NSString *stem = [baseName stringByDeletingPathExtension];
    NSString *ext = [baseName pathExtension];
    for (int attempt = 1; attempt <= 9999; attempt++) {
        NSString *candName = baseName;
        if (attempt > 1) {
            candName = ([ext length] > 0 && [stem length] > 0)
                           ? [NSString stringWithFormat:@"%@ %d.%@", stem, attempt, ext]
                           : [NSString stringWithFormat:@"%@ %d", baseName, attempt];
        }
        NSString *targetPath = [trashDir stringByAppendingPathComponent:candName];
        NSError *moveErr = nil;
        if ([self moveItemAtPath:srcPath toPath:targetPath error:&moveErr]) {
            if (outResultingURL != NULL)
                *outResultingURL = [NSURL fileURLWithPath:targetPath];
            return YES;
        }
        if (moveErr != nil && [[moveErr domain] isEqualToString:NSPOSIXErrorDomain] &&
            [moveErr code] == EEXIST) {
            continue;
        }
        if (error != NULL)
            *error = moveErr;
        return NO;
    }
    if (error != NULL)
        *error = NSFileManagerErrorForErrno(EEXIST, YES);
    return NO;
}

-(BOOL)copyPath:(NSString *)src toPath:(NSString *)dest handler:handler {
    NSError *error = nil;
    if ([handler respondsToSelector:@selector(fileManager:willProcessPath:)])
        [handler fileManager:self willProcessPath:src];

    if ([self copyItemAtPath:src toPath:dest error:&error] == NO) {
        if (handler != nil) {
            [self _errorHandler:handler src:src dest:dest operation:[error description]];
        }
        return NO;
    }
    
    return YES;
}

-(BOOL)copyItemAtPath:(NSString *)fromPath toPath:(NSString *)toPath error:(NSError **)error
{
    if (fromPath == nil || toPath == nil) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, NO);
        return NO;
    }

    const char *src = [fromPath fileSystemRepresentation];
    const char *dst = [toPath fileSystemRepresentation];
    struct stat srcStat;
    struct stat dstStat;

    if (src == NULL || lstat(src, &srcStat) != 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(src == NULL ? ENOENT : errno, NO);
        return NO;
    }

    if (dst == NULL || lstat(dst, &dstStat) == 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(dst == NULL ? EINVAL : EEXIST, YES);
        return NO;
    }

    /* 1. Fast CoW + xattr-preserving clonefile(2) when supported by the volume. */
    if (clonefile != NULL) {
        if (clonefile(src, dst, 0) == 0)
            return YES;
        int cerr = errno;
        if (cerr != ENOTSUP && cerr != EOPNOTSUPP && cerr != EXDEV &&
            cerr != EINVAL && cerr != ENOSYS) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(cerr, YES);
            return NO;
        }
    }

    /* 2. Fallback to copyfile(3) COPYFILE_ALL (preserves data, mode, times, xattrs). */
    if (copyfile != NULL) {
        uint32_t flags = COPYFILE_ALL | (S_ISDIR(srcStat.st_mode) ? COPYFILE_RECURSIVE : 0U);
        if (copyfile(src, dst, NULL, flags) == 0)
            return YES;
    }

    /* 3. POSIX + xattr fallback. */
    if (S_ISLNK(srcStat.st_mode)) {
        char linkBuf[MAXPATHLEN + 1];
        ssize_t len = readlink(src, linkBuf, MAXPATHLEN);
        if (len < 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, NO);
            return NO;
        }
        linkBuf[len] = '\0';
        if (symlink(linkBuf, dst) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        NSFileManagerCopyXattrs(src, dst);
        return YES;
    }

    if (!S_ISDIR(srcStat.st_mode)) {
        int r, w;
        char buf[16384];
        ssize_t count;

        if ((w = open(dst, O_WRONLY | O_CREAT | O_EXCL, srcStat.st_mode & 07777)) == -1) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        if ((r = open(src, O_RDONLY)) == -1) {
            int rerr = errno;
            close(w);
            unlink(dst);
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(rerr, NO);
            return NO;
        }

        while ((count = read(r, buf, sizeof(buf))) > 0) {
            ssize_t off = 0;
            while (off < count) {
                ssize_t written = write(w, buf + off, (size_t)(count - off));
                if (written < 0) {
                    count = -1;
                    break;
                }
                off += written;
            }
            if (count < 0)
                break;
        }

        int ioErr = (count == -1) ? errno : 0;
        close(w);
        close(r);

        if (count == -1) {
            unlink(dst);
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(ioErr, YES);
            return NO;
        }
        chmod(dst, srcStat.st_mode & 07777);
        struct timeval times[2];
        times[0].tv_sec = srcStat.st_atimespec.tv_sec;
        times[0].tv_usec = (suseconds_t)(srcStat.st_atimespec.tv_nsec / 1000);
        times[1].tv_sec = srcStat.st_mtimespec.tv_sec;
        times[1].tv_usec = (suseconds_t)(srcStat.st_mtimespec.tv_nsec / 1000);
        (void)utimes(dst, times);
        NSFileManagerCopyXattrs(src, dst);
        return YES;
    } else {
        if (mkdir(dst, (srcStat.st_mode & 07777) ? (srcStat.st_mode & 07777) : FOUNDATION_DIR_MODE) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }

        NSArray *files = [self directoryContentsAtPath:fromPath];
        NSInteger i, count = [files count];
        for (i = 0; i < count; i++) {
            NSString *name = [files objectAtIndex:i];
            if ([name isEqualToString:@"."] || [name isEqualToString:@".."])
                continue;
            NSString *subsrc = [fromPath stringByAppendingPathComponent:name];
            NSString *subdst = [toPath stringByAppendingPathComponent:name];
            if (![self copyItemAtPath:subsrc toPath:subdst error:error])
                return NO;
        }
        chmod(dst, srcStat.st_mode & 07777);
        NSFileManagerCopyXattrs(src, dst);
    }

    return YES;
}
-(NSString *)currentDirectoryPath {
    char  path[MAXPATHLEN+1];

    if (getcwd(path, sizeof(path)) != NULL)
        return [NSString stringWithCString:path];

    return nil;
}

-(NSString *)pathContentOfSymbolicLinkAtPath:(NSString *)path {
    char linkbuf[MAXPATHLEN+1];
    size_t length;

    length = readlink([path fileSystemRepresentation], linkbuf, MAXPATHLEN);
    if (length ==-1)
        return nil;

    linkbuf[length] = 0;
    return [NSString stringWithCString:linkbuf];
}


-(NSDictionary *)attributesOfFileSystemForPath:(NSString *)path error:(NSError **)error {
    struct statfs statfsBuf;
    struct stat statBuf;

    if (path == nil || statfs([path fileSystemRepresentation], &statfsBuf) != 0 || stat([path fileSystemRepresentation], &statBuf) != 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(path == nil ? ENOENT : errno, NO);
        return nil;
    }

    return [NSDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithLongLong:(long long)statfsBuf.f_blocks * statfsBuf.f_bsize], NSFileSystemSize,
        [NSNumber numberWithLongLong:(long long)statfsBuf.f_bavail * statfsBuf.f_bsize], NSFileSystemFreeSize,
        [NSNumber numberWithUnsignedLongLong:statfsBuf.f_files], NSFileSystemNodes,
        [NSNumber numberWithUnsignedLongLong:statfsBuf.f_ffree], NSFileSystemFreeNodes,
        [NSNumber numberWithLongLong:(long long)statBuf.st_dev], NSFileSystemNumber,
        nil];
}

// Apple: -attributesOfItemAtPath:error: is the public API and must return
// the file attributes (including NSFileSize).  The base NSFileManager stub
// returned nil, so callers could never read a file's size.
-(NSDictionary *)attributesOfItemAtPath:(NSString *)path error:(NSError **)error {
   // Apple returns the item's own attributes: a symlink reports
   // NSFileTypeSymbolicLink, even when dangling (host probe).
   NSDictionary *result=[self fileAttributesAtPath:path traverseLink:NO];

   if(result==nil && error!=NULL)
    *error=NSFileManagerErrorForErrno(errno, NO);
   return result;
}

-(BOOL)contentsEqualAtPath:(NSString *)path1 andPath:(NSString *)path2 {
    NSDictionary *a1=[self attributesOfItemAtPath:path1 error:NULL];
    NSDictionary *a2=[self attributesOfItemAtPath:path2 error:NULL];
    NSString *t1=[a1 objectForKey:NSFileType], *t2=[a2 objectForKey:NSFileType];

    if(t1==nil || ![t1 isEqual:t2])
        return NO;

    if([t1 isEqualToString:NSFileTypeDirectory]) {
        NSArray *n1=[[self contentsOfDirectoryAtPath:path1 error:NULL] sortedArrayUsingSelector:@selector(compare:)];
        NSArray *n2=[[self contentsOfDirectoryAtPath:path2 error:NULL] sortedArrayUsingSelector:@selector(compare:)];
        NSString *name;

        if(![n1 isEqual:n2])
            return NO;
        for(name in n1)
            if(![self contentsEqualAtPath:[path1 stringByAppendingPathComponent:name]
                                  andPath:[path2 stringByAppendingPathComponent:name]])
                return NO;
        return YES;
    }
    if([t1 isEqualToString:NSFileTypeSymbolicLink])
        return [[self destinationOfSymbolicLinkAtPath:path1 error:NULL]
                isEqual:[self destinationOfSymbolicLinkAtPath:path2 error:NULL]];
    if([t1 isEqualToString:NSFileTypeRegular])
        return [[NSData dataWithContentsOfFile:path1] isEqual:[NSData dataWithContentsOfFile:path2]];
    return NO;
}

-(NSDictionary *)fileAttributesAtPath:(NSString *)path traverseLink:(BOOL)traverse {
    NSMutableDictionary *result=[NSMutableDictionary dictionary];
    struct stat statBuf;
    struct passwd *pwd;
    struct group *grp;
    const char *fsPath = [path fileSystemRepresentation];

    if (fsPath == NULL)
        return nil;

    if (traverse) {
        if (stat(fsPath, &statBuf) != 0) {
            if (errno != ELOOP || lstat(fsPath, &statBuf) != 0)
                return nil;
        }
    } else if (lstat(fsPath, &statBuf) != 0) {
        return nil;
    }

    [result setObject:[NSNumber numberWithUnsignedLong:statBuf.st_size]
               forKey:NSFileSize];
    [result setObject:[NSDate dateWithTimeIntervalSince1970:statBuf.st_mtime]
               forKey:NSFileModificationDate];

    // User/group names don't always exist for the IDs in the filesystem.
    // If we don't check for NULLs, we'll segfault.
    pwd = getpwuid(statBuf.st_uid);
    if (pwd != NULL)
        [result setObject:[NSString stringWithCString:pwd->pw_name]
                   forKey:NSFileOwnerAccountName];

    grp = getgrgid(statBuf.st_gid);
    if (grp != NULL)
        [result setObject:[NSString stringWithCString:grp->gr_name]
                   forKey:NSFileGroupOwnerAccountName];

    [result setObject:[NSNumber numberWithUnsignedLong:statBuf.st_nlink]
               forKey:NSFileReferenceCount];
    [result setObject:[NSNumber numberWithUnsignedLong:statBuf.st_ino]
               forKey:NSFileIdentifier];
    [result setObject:[NSNumber numberWithUnsignedLong:statBuf.st_dev]
               forKey:NSFileDeviceIdentifier];
    [result setObject:[NSNumber numberWithUnsignedLong:(statBuf.st_mode & 07777)]
               forKey:NSFilePosixPermissions];
    [result setObject:[NSNumber numberWithUnsignedLong:statBuf.st_uid]
               forKey:NSFileOwnerAccountID];
    /* The extension-hidden flag lives in Finder metadata, not in stat(). */
    [result setObject:[NSNumber numberWithBool:NO]
               forKey:NSFileExtensionHidden];
    [result setObject:[NSNumber numberWithBool:(statBuf.st_flags & UF_IMMUTABLE) != 0]
               forKey:NSFileImmutable];

    // ugh.. skip this if we can
    if (!S_ISREG(statBuf.st_mode)) {
        if (S_ISDIR(statBuf.st_mode))
            [result setObject:NSFileTypeDirectory forKey:NSFileType];
        else if (S_ISCHR(statBuf.st_mode))
            [result setObject:NSFileTypeCharacterSpecial forKey:NSFileType];
        else if (S_ISBLK(statBuf.st_mode))
            [result setObject:NSFileTypeBlockSpecial forKey:NSFileType];
        else if (S_ISFIFO(statBuf.st_mode))
            [result setObject:NSFileTypeFIFO forKey:NSFileType];
        else if (S_ISLNK(statBuf.st_mode))
            [result setObject:NSFileTypeSymbolicLink forKey:NSFileType];
        else if (S_ISSOCK(statBuf.st_mode))
            [result setObject:NSFileTypeSocket forKey:NSFileType];
    }
    else
        [result setObject:NSFileTypeRegular forKey:NSFileType];

    return result;
}

-(BOOL)isReadableFileAtPath:(NSString *)path {
    return access([path fileSystemRepresentation], R_OK) ? NO : YES;
}

-(BOOL)isWritableFileAtPath:(NSString *)path {
    return access([path fileSystemRepresentation], W_OK) ? NO : YES;
}

-(BOOL)isExecutableFileAtPath:(NSString *)path {
    return access([path fileSystemRepresentation], X_OK) ? NO : YES;
}

-(BOOL)isDeletableFileAtPath:(NSString *)path {
    if (path == nil || [path length] == 0)
        return NO;

    NSString *std = [path stringByStandardizingPath];
    if ([std isEqualToString:@"/"])
        return NO;

    NSString *parent = [std stringByDeletingLastPathComponent];
    if (parent == nil || [parent length] == 0)
        parent = @".";

    const char *parentFs = [parent fileSystemRepresentation];
    if (parentFs == NULL || access(parentFs, W_OK | X_OK) != 0)
        return NO;

    struct stat parentStat;
    if (stat(parentFs, &parentStat) != 0)
        return NO;
#ifdef UF_IMMUTABLE
    if ((parentStat.st_flags & (UF_IMMUTABLE | SF_IMMUTABLE)) != 0)
        return NO;
#endif

    const char *fsPath = [std fileSystemRepresentation];
    struct stat fileStat;
    if (fsPath != NULL && lstat(fsPath, &fileStat) == 0) {
        if ((parentStat.st_mode & S_ISVTX) != 0) {
            uid_t uid = geteuid();
            if (uid != 0 && fileStat.st_uid != uid && parentStat.st_uid != uid)
                return NO;
        }
    }
    return YES;
}

-(NSArray *)componentsToDisplayForPath:(NSString *)path {
    if (path == nil || [path length] == 0)
        return nil;

    const char *fsPath = [path fileSystemRepresentation];
    struct stat st;
    if (fsPath == NULL || lstat(fsPath, &st) != 0)
        return nil;

    NSArray *comps = [path pathComponents];
    NSUInteger count = [comps count];
    if (count == 0)
        return nil;

    NSMutableArray *display = [NSMutableArray arrayWithCapacity:count];
    NSString *cur = @"";
    for (NSUInteger i = 0; i < count; i++) {
        NSString *comp = [comps objectAtIndex:i];
        if (i == count - 1 && count > 1 && [comp isEqualToString:@"/"])
            break;
        if (i == 0)
            cur = comp;
        else
            cur = [cur stringByAppendingPathComponent:comp];
        NSString *name = [self displayNameAtPath:cur];
        [display addObject:(name != nil ? name : comp)];
    }
    return display;
}

-(BOOL)createSymbolicLinkAtPath:(NSString *)path withDestinationPath:(NSString *)destPath error:(NSError **)error {
    if (symlink([destPath fileSystemRepresentation], [path fileSystemRepresentation]) != 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(errno, YES);
        return NO;
    }
    return YES;
}

-(BOOL)createSymbolicLinkAtPath:(NSString *)path pathContent:(NSString *)otherPath {
    return (symlink([otherPath fileSystemRepresentation], [path fileSystemRepresentation]) == 0);
}

-(BOOL)setAttributes:(NSDictionary *)attributes ofItemAtPath:(NSString *)path error:(NSError **)error
{
    const char *cpath = [path fileSystemRepresentation];
    id value;

    if (cpath == NULL) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, YES);
        return NO;
    }

    value = [attributes objectForKey:NSFileImmutable];
    if (value != nil) {
        struct stat statBuf;
        if (stat(cpath, &statBuf) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        u_int flags = statBuf.st_flags;
        if ([value boolValue])
            flags |= UF_IMMUTABLE;
        else
            flags &= ~UF_IMMUTABLE;
        if (chflags(cpath, flags) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
    }

    value = [attributes objectForKey:NSFilePosixPermissions];
    if (value != nil && chmod(cpath, (mode_t)[value unsignedLongValue]) != 0) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(errno, YES);
        return NO;
    }

    value = [attributes objectForKey:NSFileModificationDate];
    if (value != nil) {
        struct stat statBuf;
        struct utimbuf times;

        if (stat(cpath, &statBuf) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        times.actime = statBuf.st_atime;
        times.modtime = (time_t)[value timeIntervalSince1970];
        if (utime(cpath, &times) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
    }

    return YES;
}

-(const char *)fileSystemRepresentationWithPath:(NSString *)path {
    NSUInteger i, length = [path length];
    for (i = 0; i < length; i++)
        if ([path characterAtIndex:i] > 0x7f)
            return [[path decomposedStringWithCanonicalMapping] cStringUsingEncoding:NSUTF8StringEncoding];
    return [path cStringUsingEncoding:NSUTF8StringEncoding];
}

-(NSString *)destinationOfSymbolicLinkAtPath:(NSString *)path error:(NSError **)error {
    char destination[MAXPATHLEN+1];
    ssize_t bytes;

    bytes = readlink([path fileSystemRepresentation], destination, MAXPATHLEN);

    if (bytes == -1) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(errno, NO);
        return nil;
    }

    destination[bytes] = 0;

    return [NSString stringWithCString:destination encoding:NSUTF8StringEncoding];
}

-(NSString *)stringWithFileSystemRepresentation:(const char *)string length:(NSUInteger)length {
    if (string == NULL)
        return nil;
    return [[[NSString alloc] initWithBytes:string length:length encoding:NSUTF8StringEncoding] autorelease];
}

-(NSArray *)subpathsOfDirectoryAtPath:(NSString *)path error:(NSError **)error {
    NSMutableArray *result;

    if (path == nil || ![self fileExistsAtPath:path]) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, NO);
        return nil;
    }
    if (![self _isDirectory:path])
        return [NSArray array];

    result = [NSMutableArray array];
    NSFileManagerCollectSubpaths(self, path, @"", result);
    return result;
}

-(BOOL)linkItemAtPath:(NSString *)fromPath toPath:(NSString *)toPath error:(NSError **)error {
    if (link([fromPath fileSystemRepresentation], [toPath fileSystemRepresentation]) != 0) {
        int err = errno;
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(err, err == EEXIST);
        return NO;
    }
    return YES;
}

@end
#endif
