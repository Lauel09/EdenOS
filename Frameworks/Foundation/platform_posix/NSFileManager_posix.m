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
#include <dirent.h>
#include <errno.h>

static NSError *NSFileManagerErrorForErrno(int err, BOOL writing);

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
   return NSAllocateObject([NSFileManager_posix class],0,NULL);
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
    NSString *path = [url path];
    NSArray *names = [self contentsOfDirectoryAtPath:path error:error];
    NSMutableArray *result;
    NSUInteger i, count;

    if (names == nil)
        return nil;

    result = [NSMutableArray array];
    count = [names count];
    for (i = 0; i < count; i++) {
        NSString *name = [names objectAtIndex:i];
        NSString *fullPath;
        BOOL isDirectory = NO;

        if ((mask & NSDirectoryEnumerationSkipsHiddenFiles) && [name hasPrefix:@"."])
            continue;
        fullPath = [path stringByAppendingPathComponent:name];
        [self fileExistsAtPath:fullPath isDirectory:&isDirectory];
        [result addObject:[NSURL fileURLWithPath:fullPath isDirectory:isDirectory]];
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

    if ([self removeItemAtPath:path error:&error] == NO && handler != nil) {
        [self _errorHandler:handler src:path dest:@"" operation:[error description]];
        return NO;
    }
    
    return YES;
}


-(BOOL)movePath:(NSString *)src toPath:(NSString *)dest handler:handler {
    NSError *error = nil;
    
    if ([handler respondsToSelector:@selector(fileManager:willProcessPath:)])
        [handler fileManager:self willProcessPath:src];

    if ([self moveItemAtPath:src toPath:dest error:&error] == NO && handler != nil) {
        [self _errorHandler:handler src:src dest:dest operation:[error description]];
        return NO;
    }
    
    return YES;
}

- (BOOL)moveItemAtPath:(NSString *)srcPath toPath:(NSString *)dstPath error:(NSError **)error
{
    BOOL isDirectory;

    if ([self fileExistsAtPath:srcPath isDirectory:&isDirectory] == NO) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, YES);
        return NO;
    }
    if ([self fileExistsAtPath:dstPath isDirectory:&isDirectory] == YES) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(EEXIST, YES);
        return NO;
    }

    if (rename([srcPath fileSystemRepresentation], [dstPath fileSystemRepresentation]) == 0)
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

-(BOOL)copyPath:(NSString *)src toPath:(NSString *)dest handler:handler {
    NSError *error = nil;
    if ([self copyItemAtPath:src toPath:dest error:&error] == NO && handler != nil) {
        [self _errorHandler:handler src:src dest:dest operation:[error description]];
        return NO;
    }
    
    return YES;
}

-(BOOL)copyItemAtPath:(NSString *)fromPath toPath:(NSString *)toPath error:(NSError **)error
{
    BOOL isDirectory;
    
    if(![self fileExistsAtPath:fromPath isDirectory:&isDirectory]) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(ENOENT, NO);
        return NO;
    }    

    if ([self fileExistsAtPath:toPath]) {
        if (error != NULL)
            *error = NSFileManagerErrorForErrno(EEXIST, YES);
        return NO;
    }
    
    if (!isDirectory){
        int r, w;
        char buf[4096];
        ssize_t count;
        struct stat srcStat;
        
        if ((w = open([toPath fileSystemRepresentation], O_WRONLY|O_CREAT|O_EXCL, FOUNDATION_FILE_MODE)) == -1) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        if ((r = open([fromPath fileSystemRepresentation], O_RDONLY)) == -1) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, NO);
            close(w);
            return NO;

        }
        
        while ((count = read(r, &buf, sizeof(buf))) > 0) {
            if (write(w, &buf, count) != count) {
                count = -1;
                break;
            }
        }
        
        close(w);
        close(r);
        
        if (count == -1) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        if (stat([fromPath fileSystemRepresentation], &srcStat) == 0)
            chmod([toPath fileSystemRepresentation], srcStat.st_mode & 07777);
        return YES;
    }
    else {
        NSArray *files;
        NSInteger      i,count;
        
        if (mkdir([toPath fileSystemRepresentation], FOUNDATION_DIR_MODE) != 0) {
            if (error != NULL)
                *error = NSFileManagerErrorForErrno(errno, YES);
            return NO;
        }
        
        //if (chdir([dest fileSystemRepresentation]) != 0)
        //    return [self _errorHandler:handler src:src dest:dest operation:@"copyPath: chdir(subdir)"];
        
        files = [self directoryContentsAtPath:fromPath];
        count = [files count];
        
        for(i=0;i<count;i++){
            NSString *name=[files objectAtIndex:i];
            NSString *subsrc, *subdst;
            
            if ([name isEqualToString:@"."] || [name isEqualToString:@".."])
                continue;
            
            subsrc=[fromPath stringByAppendingPathComponent:name];
            subdst=[toPath stringByAppendingPathComponent:name];
            
            if([self copyItemAtPath:subsrc toPath:subdst error:error] == NO) {
                if (error != NULL) {
                    //TODO set error
                }
                return NO;
            }
        }
        
        //if (chdir("..") != 0)
        //    return [self _errorHandler:handler src:src dest:dest operation:@"copyPath: chdir(..)"];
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

    if (lstat([path fileSystemRepresentation], &statBuf) != 0)
        return nil;

    // (Not in POSIX.1-1996.)
    if (S_ISLNK(statBuf.st_mode) && traverse) {
        NSString *linkContents = [self pathContentOfSymbolicLinkAtPath:path];
        return [self fileAttributesAtPath:linkContents traverseLink:traverse];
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
