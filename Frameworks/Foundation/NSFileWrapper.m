/* ravynOS NSFileWrapper, clean-room from the public Foundation/NSFileWrapper.h
   interface and host behaviour probes (tools/tests/diff-cf). */
#import <Foundation/NSFileWrapper.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSMutableArray.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSString.h>
#import <Foundation/NSData.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSError.h>
#import <Foundation/NSException.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/FoundationErrors.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSFileCoordinator.h>
#import <Foundation/NSKeyedArchiver.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <math.h>

enum {
    F12FWRegular = 0,
    F12FWDirectory = 1,
    F12FWSymlink = 2
};

@interface NSFileWrapper ()
@property (assign) NSFileWrapper *parent;
- (instancetype)_initWithType:(NSInteger)type;
- (NSString *)_uniqueKeyFor:(NSString *)base except:(NSFileWrapper *)except;
- (BOOL)_writeToURL:(NSURL *)url options:(NSFileWrapperWritingOptions)options updateName:(BOOL)updateName name:(NSString *)name error:(NSError **)outError;
- (BOOL)_readFromPath:(NSString *)path options:(NSFileWrapperReadingOptions)options error:(NSError **)outError;
@end

static NSError *F12FWError(NSInteger cocoaCode, int posixCode, NSString *path, NSURL *url) {
    NSError *under = [[NSError alloc] initWithDomain:NSPOSIXErrorDomain code:posixCode userInfo:nil];
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    [info setObject:under forKey:NSUnderlyingErrorKey];
    if (path) [info setObject:path forKey:NSFilePathErrorKey];
    if (url) [info setObject:url forKey:@"NSURL"];
    NSError *err = [[NSError alloc] initWithDomain:NSCocoaErrorDomain code:cocoaCode userInfo:info];
    [under release];
    return [err autorelease];
}

static void F12FWSetError(NSError **outError, NSError *err) {
    if (outError) *outError = err;
}

@implementation NSFileWrapper

@synthesize parent = _parent;

- (instancetype)_initWithType:(NSInteger)type {
    self = [super init];
    if (self) {
        _type = type;
        _fileAttributes = [[NSMutableDictionary alloc] init];
        if (type == F12FWRegular) {
            [_fileAttributes setObject:NSFileTypeRegular forKey:NSFileType];
            [_fileAttributes setObject:[NSNumber numberWithInt:438] forKey:NSFilePosixPermissions];
            [_fileAttributes setObject:[NSDate date] forKey:NSFileModificationDate];
            _contents = [[NSData data] retain];
            _children = nil;
        } else if (type == F12FWDirectory) {
            [_fileAttributes setObject:NSFileTypeDirectory forKey:NSFileType];
            [_fileAttributes setObject:[NSNumber numberWithInt:511] forKey:NSFilePosixPermissions];
            _contents = nil;
            _children = [[NSMutableDictionary alloc] init];
        } else {
            [_fileAttributes setObject:NSFileTypeSymbolicLink forKey:NSFileType];
            [_fileAttributes setObject:[NSNumber numberWithInt:438] forKey:NSFilePosixPermissions];
            _contents = nil;
            _children = nil;
        }
        _childrenLoaded = YES;
    }
    return self;
}

- (instancetype)initRegularFileWithContents:(NSData *)contents {
    self = [self _initWithType:F12FWRegular];
    if (self) {
        [_contents release];
        _contents = contents ? [contents copy] : [[NSData data] retain];
    }
    return self;
}

- (instancetype)initDirectoryWithFileWrappers:(NSDictionary *)children {
    self = [self _initWithType:F12FWDirectory];
    if (self && children) {
        for (id key in children) {
            id child = [children objectForKey:key];
            if (![child isKindOfClass:[NSFileWrapper class]]) continue;
            NSFileWrapper *cw = (NSFileWrapper *)child;
            if (!cw->_preferredFilename) {
                [cw setPreferredFilename:[key description]];
            }
            NSString *base = cw->_preferredFilename;
            NSString *unique = [self _uniqueKeyFor:base except:cw];
            [_children setObject:cw forKey:unique];
            cw->_parent = self;
        }
    }
    return self;
}

- (instancetype)initSymbolicLinkWithDestinationURL:(NSURL *)url {
    self = [self _initWithType:F12FWSymlink];
    if (self) {
        _linkDestination = [url copy];
    }
    return self;
}

- (instancetype)initWithSerializedRepresentation:(NSData *)data {
    if (!data) return nil;
    id obj = nil;
    @try {
        NSKeyedUnarchiver *u = [[NSKeyedUnarchiver alloc] initForReadingWithData:data];
        obj = [[u decodeObjectForKey:@"root"] retain];
        [u release];
    } @catch (NSException *e) {
        obj = nil;
    }
    if (!obj || ![obj isKindOfClass:[NSFileWrapper class]]) { [obj release]; return nil; }
    return (NSFileWrapper *)obj;
}

- (instancetype)initWithURL:(NSURL *)url options:(NSFileWrapperReadingOptions)options error:(NSError **)outError {
    NSString *path = [url path];
    if (!path) {
        F12FWSetError(outError, F12FWError(260, ENOENT, path, url));
        return nil;
    }
    self = [self _initWithType:F12FWRegular];
    if (self) {
        if (![self _readFromPath:path options:options error:outError]) {
            [self release];
            return nil;
        }
        _filename = [[path lastPathComponent] copy];
        _preferredFilename = [[path lastPathComponent] copy];
    }
    return self;
}

- (BOOL)_readFromPath:(NSString *)path options:(NSFileWrapperReadingOptions)options error:(NSError **)outError {
    (void)options;
    struct stat st;
    if (lstat([path fileSystemRepresentation], &st) != 0) {
        F12FWSetError(outError, F12FWError(260, errno ? errno : ENOENT, path, nil));
        return NO;
    }
    NSFileManager *fm = [NSFileManager defaultManager];
    [_contents release];
    _contents = nil;
    [_linkDestination release];
    _linkDestination = nil;
    [_children release];
    _children = nil;
    [_fileAttributes release];
    _fileAttributes = [[NSMutableDictionary alloc] init];

    if (S_ISLNK(st.st_mode)) {
        _type = F12FWSymlink;
        char buf[4096];
        ssize_t n = readlink([path fileSystemRepresentation], buf, sizeof(buf) - 1);
        if (n < 0) {
            F12FWSetError(outError, F12FWError(257, errno ? errno : ENOENT, path, nil));
            return NO;
        }
        buf[n] = 0;
        NSString *dest = [NSString stringWithUTF8String:buf];
        NSString *resolved;
        if ([dest hasPrefix:@"/"]) resolved = dest;
        else resolved = [[path stringByDeletingLastPathComponent] stringByAppendingPathComponent:dest];
        struct stat dst;
        if (stat([resolved fileSystemRepresentation], &dst) != 0) {
            F12FWSetError(outError, F12FWError(257, errno ? errno : ENOENT, path, nil));
            return NO;
        }
        _linkDestination = [[NSURL fileURLWithPath:dest] retain];
        NSDictionary *attrs = [fm attributesOfItemAtPath:path error:nil];
        if (attrs) [_fileAttributes addEntriesFromDictionary:attrs];
        [_fileAttributes setObject:NSFileTypeSymbolicLink forKey:NSFileType];
        return YES;
    }
    if (S_ISDIR(st.st_mode)) {
        _type = F12FWDirectory;
        _children = [[NSMutableDictionary alloc] init];
        NSDictionary *attrs = [fm attributesOfItemAtPath:path error:nil];
        if (attrs) [_fileAttributes addEntriesFromDictionary:attrs];
        [_fileAttributes setObject:NSFileTypeDirectory forKey:NSFileType];
        NSArray *names = [fm contentsOfDirectoryAtPath:path error:nil];
        for (NSString *name in names) {
            NSString *childPath = [path stringByAppendingPathComponent:name];
            NSFileWrapper *child = [[NSFileWrapper alloc] initWithURL:[NSURL fileURLWithPath:childPath] options:options error:nil];
            if (child) {
                [_children setObject:child forKey:name];
                child->_parent = self;
                [child release];
            }
        }
        return YES;
    }
    if (S_ISREG(st.st_mode)) {
        _type = F12FWRegular;
        NSData *data = [NSData dataWithContentsOfFile:path];
        if (!data) {
            F12FWSetError(outError, F12FWError(260, errno ? errno : ENOENT, path, nil));
            return NO;
        }
        _contents = [data retain];
        NSDictionary *attrs = [fm attributesOfItemAtPath:path error:nil];
        if (attrs) [_fileAttributes addEntriesFromDictionary:attrs];
        [_fileAttributes setObject:NSFileTypeRegular forKey:NSFileType];
        return YES;
    }
    F12FWSetError(outError, F12FWError(260, ENOTSUP, path, nil));
    return NO;
}

- (void)dealloc {
    if (_children) {
        for (NSFileWrapper *child in [_children allValues]) {
            if (child->_parent == self) child->_parent = nil;
        }
    }
    [_children release];
    [_contents release];
    [_linkDestination release];
    [_preferredFilename release];
    [_filename release];
    [_fileAttributes release];
    [super dealloc];
}

- (BOOL)isDirectory { return _type == F12FWDirectory; }
- (BOOL)isRegularFile { return _type == F12FWRegular; }
- (BOOL)isSymbolicLink { return _type == F12FWSymlink; }

- (NSString *)preferredFilename { return _preferredFilename; }

- (void)setPreferredFilename:(NSString *)v {
    if (!v || [v length] == 0) {
        [NSException raise:NSInvalidArgumentException
            format:@"-[NSFileWrapper setPreferredFilename:] *** preferredFilename cannot be empty."];
    }
    [_preferredFilename release];
    _preferredFilename = [v copy];
    if (_parent && _parent->_children) {
        NSString *oldKey = nil;
        NSEnumerator *e = [_parent->_children keyEnumerator];
        id k;
        while ((k = [e nextObject]) != nil) {
            if ([_parent->_children objectForKey:k] == self) { oldKey = k; break; }
        }
        if (oldKey && ![oldKey isEqualToString:v]) {
            [_parent->_children removeObjectForKey:oldKey];
            NSString *unique = [_parent _uniqueKeyFor:v except:self];
            [_parent->_children setObject:self forKey:unique];
            [_preferredFilename release];
            _preferredFilename = [unique copy];
        }
    }
}

- (NSString *)filename { return _filename; }
- (void)setFilename:(NSString *)v { [_filename release]; _filename = [v copy]; }

- (NSDictionary *)fileAttributes {
    return [[_fileAttributes copy] autorelease];
}

- (void)setFileAttributes:(NSDictionary *)v {
    if (!v || ![v objectForKey:NSFileType] || ![v objectForKey:NSFilePosixPermissions]) {
        [NSException raise:NSInvalidArgumentException
            format:@"-[NSFileWrapper setFileAttributes:] *** file attributes cannot be nil and must contain at least NSFileType and NSFilePosixPermissions."];
    }
    [_fileAttributes release];
    _fileAttributes = [[v mutableCopy] retain];
    id type = [v objectForKey:NSFileType];
    if ([type isEqualToString:NSFileTypeRegular]) _type = F12FWRegular;
    else if ([type isEqualToString:NSFileTypeDirectory]) _type = F12FWDirectory;
    else if ([type isEqualToString:NSFileTypeSymbolicLink]) _type = F12FWSymlink;
}

- (NSData *)regularFileContents {
    if (_type != F12FWRegular) {
        [NSException raise:NSInternalInconsistencyException
            format:@"-[NSFileWrapper regularFileContents] *** this method is only for regular file type NSFileWrappers"];
    }
    return [[_contents copy] autorelease];
}

- (NSString *)symbolicLinkDestination {
    if (_type != F12FWSymlink) {
        [NSException raise:NSInternalInconsistencyException
            format:@"-[NSFileWrapper symbolicLinkDestination] *** this method is only for symbolic link type NSFileWrappers"];
    }
    return [_linkDestination path];
}

- (NSURL *)symbolicLinkDestinationURL {
    if (_type != F12FWSymlink) {
        [NSException raise:NSInternalInconsistencyException
            format:@"-[NSFileWrapper symbolicLinkDestinationURL] *** this method is only for symbolic link type NSFileWrappers"];
    }
    return [[_linkDestination copy] autorelease];
}

- (NSDictionary *)fileWrappers {
    if (_type != F12FWDirectory) {
        [NSException raise:NSInternalInconsistencyException
            format:@"-[NSFileWrapper fileWrappers] *** this method is only for directory type NSFileWrappers"];
    }
    return [[_children copy] autorelease];
}

- (NSString *)_uniqueKeyFor:(NSString *)base except:(NSFileWrapper *)except {
    if (!_children) return base;
    id existing = [_children objectForKey:base];
    if (!existing || existing == (id)except) return base;
    for (int i = 1; ; i++) {
        NSString *candidate = [NSString stringWithFormat:@"%d__#$!@%%!#__%@", i, base];
        id taken = [_children objectForKey:candidate];
        if (!taken || taken == (id)except) return candidate;
    }
}

- (NSString *)addFileWrapper:(NSFileWrapper *)child {
    if (_type != F12FWDirectory) {
        [NSException raise:NSInternalInconsistencyException
            format:@"-[NSFileWrapper addFileWrapper:] *** this method is only for directory type NSFileWrappers."];
    }
    if (!child || ![child preferredFilename]) {
        [NSException raise:NSInvalidArgumentException
            format:@"-[NSFileWrapper addFileWrapper:] *** a document must have a preferredFilename before it can be added as the subdocument of another document."];
    }
    NSString *existing = [self keyForFileWrapper:child];
    if (existing) return existing;
    NSString *unique = [self _uniqueKeyFor:[child preferredFilename] except:child];
    if (!_children) _children = [[NSMutableDictionary alloc] init];
    [_children setObject:child forKey:unique];
    child->_parent = self;
    return unique;
}

- (NSString *)addSymbolicLinkWithDestination:(NSString *)path preferredFilename:(NSString *)fileName {
    NSFileWrapper *child = [[NSFileWrapper alloc] initSymbolicLinkWithDestinationURL:[NSURL fileURLWithPath:path]];
    [child setPreferredFilename:fileName];
    NSString *key = [self addFileWrapper:child];
    [child release];
    return key;
}

- (NSString *)addRegularFileWithContents:(NSData *)data preferredFilename:(NSString *)fileName {
    NSFileWrapper *child = [[NSFileWrapper alloc] initRegularFileWithContents:data];
    [child setPreferredFilename:fileName];
    NSString *key = [self addFileWrapper:child];
    [child release];
    return key;
}

- (void)removeFileWrapper:(NSFileWrapper *)child {
    NSString *key = [self keyForFileWrapper:child];
    if (key) [_children removeObjectForKey:key];
    if (child->_parent == self) child->_parent = nil;
}

- (NSString *)keyForFileWrapper:(NSFileWrapper *)child {
    if (_type != F12FWDirectory || !_children) return nil;
    NSEnumerator *e = [_children keyEnumerator];
    id k;
    while ((k = [e nextObject]) != nil) {
        if ([_children objectForKey:k] == (id)child) return k;
    }
    return nil;
}

- (BOOL)_writeToURL:(NSURL *)url options:(NSFileWrapperWritingOptions)options updateName:(BOOL)updateName name:(NSString *)name error:(NSError **)outError {
    NSString *path = [url path];
    if (!path) {
        F12FWSetError(outError, F12FWError(4, ENOENT, path, url));
        return NO;
    }
    NSFileManager *fm = [NSFileManager defaultManager];
    BOOL ok = NO;
    if (_type == F12FWDirectory) {
        BOOL exists = [fm fileExistsAtPath:path];
        struct stat st;
        BOOL isDir = exists && lstat([path fileSystemRepresentation], &st) == 0 && S_ISDIR(st.st_mode);
        if (exists && !isDir) {
            F12FWSetError(outError, F12FWError(516, EEXIST, path, url));
            return NO;
        }
        if (exists && isDir && (options & NSFileWrapperWritingWithNameUpdating) == 0) {
            for (id keyObj in [[_children allKeys] copy]) {
                NSString *cp = [path stringByAppendingPathComponent:[keyObj description]];
                struct stat cst;
                if (lstat([cp fileSystemRepresentation], &cst) == 0) {
                    F12FWSetError(outError, F12FWError(516, EEXIST, path, url));
                    return NO;
                }
            }
        }
        if (!exists) {
            NSDictionary *attrs = nil;
            NSNumber *perms = [_fileAttributes objectForKey:NSFilePosixPermissions];
            if (perms) attrs = [NSDictionary dictionaryWithObject:perms forKey:NSFilePosixPermissions];
            if (![fm createDirectoryAtPath:path withIntermediateDirectories:YES attributes:attrs error:nil]) {
                F12FWSetError(outError, F12FWError(4, errno ? errno : EIO, path, url));
                return NO;
            }
        }
        ok = YES;
        for (id keyObj in [[_children allKeys] copy]) {
            NSString *key = [keyObj description];
            NSFileWrapper *child = [_children objectForKey:keyObj];
            NSURL *childURL = [NSURL fileURLWithPath:[path stringByAppendingPathComponent:key]];
            BOOL childUpdate = (options & NSFileWrapperWritingWithNameUpdating) != 0;
            if (![child _writeToURL:childURL options:options updateName:childUpdate name:key error:outError]) {
                ok = NO;
                break;
            }
        }
    } else if (_type == F12FWSymlink) {
        NSString *destPath = [_linkDestination path];
        if (!destPath) {
            F12FWSetError(outError, F12FWError(4, ENOENT, path, url));
            return NO;
        }
        {
            struct stat lst;
            if (lstat([path fileSystemRepresentation], &lst) == 0) {
                F12FWSetError(outError, F12FWError(516, EEXIST, path, url));
                return NO;
            }
        }
        if (symlink([destPath fileSystemRepresentation], [path fileSystemRepresentation]) != 0) {
            F12FWSetError(outError, F12FWError(4, errno ? errno : EIO, path, url));
            return NO;
        }
        ok = YES;
    } else {
        {
            struct stat est;
            if (lstat([path fileSystemRepresentation], &est) == 0 && S_ISDIR(est.st_mode)) {
                F12FWSetError(outError, F12FWError(512, EISDIR, path, url));
                return NO;
            }
            NSString *parentDir = [path stringByDeletingLastPathComponent];
            struct stat pst;
            if ([parentDir length] > 0 && stat([parentDir fileSystemRepresentation], &pst) != 0) {
                F12FWSetError(outError, F12FWError(4, ENOENT, path, url));
                return NO;
            }
        }
        NSData *data = _contents ?: [NSData data];
        BOOL atomic = (options & NSFileWrapperWritingAtomic) != 0;
        if (atomic) {
            NSString *tmpPath = [path stringByAppendingString:@".f12tmp"];
            if (![data writeToFile:tmpPath atomically:NO]) {
                F12FWSetError(outError, F12FWError(4, errno ? errno : EIO, path, url));
                return NO;
            }
            [fm removeItemAtPath:path error:nil];
            if (rename([tmpPath fileSystemRepresentation], [path fileSystemRepresentation]) != 0) {
                F12FWSetError(outError, F12FWError(4, errno ? errno : EIO, path, url));
                return NO;
            }
        } else {
            if (![data writeToFile:path atomically:NO]) {
                F12FWSetError(outError, F12FWError(4, errno ? errno : EIO, path, url));
                return NO;
            }
        }
        NSMutableDictionary *apply = [NSMutableDictionary dictionary];
        id mod = [_fileAttributes objectForKey:NSFileModificationDate];
        id perms = [_fileAttributes objectForKey:NSFilePosixPermissions];
        if (mod) [apply setObject:mod forKey:NSFileModificationDate];
        if (perms) [apply setObject:perms forKey:NSFilePosixPermissions];
        if ([apply count] > 0) [fm setAttributes:apply ofItemAtPath:path error:nil];
        NSDictionary *diskAttrs = [fm attributesOfItemAtPath:path error:nil];
        if (diskAttrs) {
            [_fileAttributes release];
            _fileAttributes = [[diskAttrs mutableCopy] retain];
        }
        ok = YES;
    }
    if (ok && updateName) {
        [_filename release];
        _filename = [name copy];
    }
    return ok;
}

- (BOOL)writeToURL:(NSURL *)url options:(NSFileWrapperWritingOptions)options originalContentsURL:(NSURL *)orig error:(NSError **)outError {
    (void)orig;
    return [self _writeToURL:url options:options updateName:NO name:nil error:outError];
}

- (BOOL)readFromURL:(NSURL *)url options:(NSFileWrapperReadingOptions)options error:(NSError **)outError {
    NSString *path = [url path];
    if (!path) {
        F12FWSetError(outError, F12FWError(260, ENOENT, path, url));
        return NO;
    }
    NSFileWrapper *tmp = [[NSFileWrapper alloc] _initWithType:F12FWRegular];
    BOOL ok = [tmp _readFromPath:path options:options error:outError];
    if (!ok) {
        [tmp release];
        return NO;
    }
    [_contents release];
    _contents = [tmp->_contents retain];
    [_linkDestination release];
    _linkDestination = [tmp->_linkDestination retain];
    [_children release];
    _children = [tmp->_children retain];
    if (_children) {
        for (NSFileWrapper *child in [_children allValues]) child->_parent = self;
    }
    [_fileAttributes release];
    _fileAttributes = [tmp->_fileAttributes retain];
    _type = tmp->_type;
    [_filename release];
    _filename = [[path lastPathComponent] copy];
    [_preferredFilename release];
    _preferredFilename = [[path lastPathComponent] copy];
    [tmp->_children release];
    tmp->_children = nil;
    [tmp->_contents release];
    tmp->_contents = nil;
    [tmp->_linkDestination release];
    tmp->_linkDestination = nil;
    [tmp->_fileAttributes release];
    tmp->_fileAttributes = nil;
    [tmp release];
    return YES;
}

- (BOOL)matchesContentsOfURL:(NSURL *)url {
    NSString *path = [url path];
    if (!path) return NO;
    struct stat st;
    if (lstat([path fileSystemRepresentation], &st) != 0) return NO;
    NSFileManager *fm = [NSFileManager defaultManager];
    if (_type == F12FWSymlink) {
        if (!S_ISLNK(st.st_mode)) return NO;
        char buf[4096];
        ssize_t n = readlink([path fileSystemRepresentation], buf, sizeof(buf) - 1);
        if (n < 0) return NO;
        buf[n] = 0;
        return [[NSString stringWithUTF8String:buf] isEqualToString:[_linkDestination path]];
    }
    if (_type == F12FWDirectory) {
        if (!S_ISDIR(st.st_mode)) return NO;
        id selfMod = [_fileAttributes objectForKey:NSFileModificationDate];
        if (!selfMod) return NO;
        NSDictionary *diskAttrs = [fm attributesOfItemAtPath:path error:nil];
        id diskMod = [diskAttrs objectForKey:NSFileModificationDate];
        if (!diskMod || ![selfMod isKindOfClass:[NSDate class]] || ![diskMod isKindOfClass:[NSDate class]]) return NO;
        if (fabs([(NSDate *)selfMod timeIntervalSinceDate:(NSDate *)diskMod]) > 0.001) return NO;
        NSArray *names = [fm contentsOfDirectoryAtPath:path error:nil];
        if ([names count] != [_children count]) return NO;
        for (id k in [_children allKeys]) {
            NSString *key = [k description];
            if (![names containsObject:key]) return NO;
            NSFileWrapper *child = [_children objectForKey:k];
            if (![child matchesContentsOfURL:[NSURL fileURLWithPath:[path stringByAppendingPathComponent:key]]]) return NO;
        }
        return YES;
    }
    if (!S_ISREG(st.st_mode)) return NO;
    id selfMod = [_fileAttributes objectForKey:NSFileModificationDate];
    NSDictionary *diskAttrs = [fm attributesOfItemAtPath:path error:nil];
    id diskMod = [diskAttrs objectForKey:NSFileModificationDate];
    if (selfMod && diskMod && [selfMod isKindOfClass:[NSDate class]] && [diskMod isKindOfClass:[NSDate class]]) {
        return fabs([(NSDate *)selfMod timeIntervalSinceDate:(NSDate *)diskMod]) <= 0.001;
    }
    NSData *diskData = [NSData dataWithContentsOfFile:path];
    return diskData != nil && [diskData isEqualToData:(_contents ?: [NSData data])];
}

- (NSData *)serializedRepresentation {
    NSMutableData *data = [NSMutableData data];
    NSKeyedArchiver *arch = [[NSKeyedArchiver alloc] initForWritingWithMutableData:data];
    [arch encodeObject:self forKey:@"root"];
    [arch finishEncoding];
    [arch release];
    return [[data copy] autorelease];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInt:_type forKey:@"type"];
    if (_contents) [coder encodeObject:_contents forKey:@"contents"];
    if (_linkDestination) [coder encodeObject:[_linkDestination path] forKey:@"linkPath"];
    if (_preferredFilename) [coder encodeObject:_preferredFilename forKey:@"preferredFilename"];
    if (_filename) [coder encodeObject:_filename forKey:@"filename"];
    if (_fileAttributes) [coder encodeObject:_fileAttributes forKey:@"fileAttributes"];
    if (_children) [coder encodeObject:_children forKey:@"children"];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _type = [coder decodeIntForKey:@"type"];
        _fileAttributes = [[coder decodeObjectForKey:@"fileAttributes"] retain];
        if (!_fileAttributes) _fileAttributes = [[NSMutableDictionary alloc] init];
        _preferredFilename = [[coder decodeObjectForKey:@"preferredFilename"] retain];
        _filename = [[coder decodeObjectForKey:@"filename"] retain];
        id contents = [coder decodeObjectForKey:@"contents"];
        _contents = contents ? [contents retain] : [[NSData data] retain];
        NSString *linkPath = [coder decodeObjectForKey:@"linkPath"];
        _linkDestination = linkPath ? [[NSURL fileURLWithPath:linkPath] retain] : nil;
        _children = [[coder decodeObjectForKey:@"children"] retain];
        if (_children) {
            for (NSFileWrapper *child in [_children allValues]) {
                if ([child isKindOfClass:[NSFileWrapper class]]) child->_parent = self;
            }
        }
        _childrenLoaded = YES;
    }
    return self;
}

+ (BOOL)supportsSecureCoding { return YES; }

@end

static NSError *_edenFMFSError(int posixCode, NSString *path) {
    NSMutableDictionary *info = [NSMutableDictionary dictionary];
    if (path != nil)
        [info setObject:path forKey:NSFilePathErrorKey];
    if (posixCode != 0) {
        NSError *underlying = [NSError errorWithDomain:NSPOSIXErrorDomain
                                                  code:posixCode
                                              userInfo:nil];
        [info setObject:underlying forKey:NSUnderlyingErrorKey];
    }
    NSInteger code = (posixCode == 0 || posixCode == ENOENT)
                         ? NSFileNoSuchFileError
                         : NSFileWriteUnknownError;
    return [NSError errorWithDomain:NSCocoaErrorDomain code:code userInfo:info];
}

@implementation NSFileManager (EdenMissingFileManagerMethods)

- (NSURL *)homeDirectoryForCurrentUser {
    return [NSURL fileURLWithPath:NSHomeDirectory() isDirectory:YES];
}

- (NSURL *)homeDirectoryForUser:(NSString *)userName {
    NSString *path = NSHomeDirectoryForUser(userName);
    return path != nil ? [NSURL fileURLWithPath:path isDirectory:YES] : nil;
}

- (BOOL)trashItemAtURL:(NSURL *)url
      resultingItemURL:(NSURL **)resultingItemURL
                 error:(NSError **)error {
    if (resultingItemURL != NULL)
        *resultingItemURL = nil;
    if (url == nil || ![url isFileURL]) {
        if (error != NULL)
            *error = _edenFMFSError(0, nil);
        return NO;
    }
    NSString *path = [url path];
    if (path == nil || ![self fileExistsAtPath:path]) {
        if (error != NULL)
            *error = _edenFMFSError(ENOENT, path);
        return NO;
    }

    NSString *trashDirectory = [NSHomeDirectory() stringByAppendingPathComponent:@".Trash"];
    if (![self fileExistsAtPath:trashDirectory]) {
        NSError *createError = nil;
        if (![self createDirectoryAtPath:trashDirectory
             withIntermediateDirectories:YES
                              attributes:nil
                                   error:&createError]) {
            /* Fall back to a per-user temporary trash if HOME is not writable
             * (for example for a non-GUI service account). */
            NSString *fallback = [NSTemporaryDirectory()
                stringByAppendingPathComponent:
                    [NSString stringWithFormat:@".Trash-%ld", (long)getuid()]];
            if ([self createDirectoryAtPath:fallback
                 withIntermediateDirectories:YES
                                  attributes:nil
                                       error:NULL]) {
                trashDirectory = fallback;
            } else {
                if (error != NULL)
                    *error = createError != nil ? createError : _edenFMFSError(0, trashDirectory);
                return NO;
            }
        }
    }

    NSString *name = [path lastPathComponent];
    if (name == nil || [name length] == 0)
        name = @"item";
    NSString *destination = [trashDirectory stringByAppendingPathComponent:name];
    if ([self fileExistsAtPath:destination]) {
        NSString *base = [name stringByDeletingPathExtension];
        NSString *extension = [name pathExtension];
        if (base == nil || [base length] == 0)
            base = name;
        for (NSUInteger index = 1; index < 100000; index++) {
            NSString *suffix = [extension length] > 0
                                   ? [NSString stringWithFormat:@"%@ %lu.%@", base, (unsigned long)index, extension]
                                   : [NSString stringWithFormat:@"%@ %lu", base, (unsigned long)index];
            destination = [trashDirectory stringByAppendingPathComponent:suffix];
            if (![self fileExistsAtPath:destination])
                break;
        }
    }

    if (rename([path fileSystemRepresentation], [destination fileSystemRepresentation]) != 0) {
        int savedErrno = errno;
        if (error != NULL)
            *error = _edenFMFSError(savedErrno, path);
        return NO;
    }
    if (resultingItemURL != NULL)
        *resultingItemURL = [NSURL fileURLWithPath:destination];
    return YES;
}

- (BOOL)replaceItemAtURL:(NSURL *)originalItemURL
           withItemAtURL:(NSURL *)newItemURL
          backupItemName:(NSString *)backupItemName
                 options:(NSFileManagerItemReplacementOptions)options
        resultingItemURL:(NSURL **)resultingItemURL
                   error:(NSError **)error {
    if (resultingItemURL != NULL)
        *resultingItemURL = nil;
    if (originalItemURL == nil || ![originalItemURL isFileURL] ||
        newItemURL == nil || ![newItemURL isFileURL]) {
        if (error != NULL)
            *error = _edenFMFSError(0, nil);
        return NO;
    }
    NSString *destinationPath = [originalItemURL path];
    NSString *sourcePath = [newItemURL path];
    if (destinationPath == nil || sourcePath == nil ||
        ![self fileExistsAtPath:destinationPath] || ![self fileExistsAtPath:sourcePath]) {
        if (error != NULL)
            *error = _edenFMFSError(ENOENT, sourcePath != nil ? sourcePath : destinationPath);
        return NO;
    }

    NSString *parent = [destinationPath stringByDeletingLastPathComponent];
    NSFileManager *fm = self;
    BOOL keepBackup = (options & NSFileManagerItemReplacementWithoutDeletingBackupItem) != 0;
    NSString *backupPath = nil;
    if (backupItemName != nil && [backupItemName length] > 0)
        backupPath = [parent stringByAppendingPathComponent:backupItemName];

    /* Match macOS: when the backup name already exists, the default and
     * metadata-only modes leave that existing backup untouched and simply
     * drop the old original; WithoutDeletingBackupItem replaces it with the
     * old original. */
    BOOL hadBackup = backupPath != nil && [fm fileExistsAtPath:backupPath];
    BOOL useNamedBackup = backupPath != nil && (!hadBackup || keepBackup);

    NSString *backupRollbackPath = nil;
    if (useNamedBackup && hadBackup) {
        backupRollbackPath = [parent stringByAppendingPathComponent:
            [NSString stringWithFormat:@".%@.backup-%d-%u",
                backupItemName, (int)getpid(), (unsigned)arc4random()]];
        if (rename([backupPath fileSystemRepresentation],
                   [backupRollbackPath fileSystemRepresentation]) != 0) {
            int savedErrno = errno;
            if (error != NULL)
                *error = _edenFMFSError(savedErrno, backupPath);
            return NO;
        }
    }

    NSString *stashPath = nil;
    if (useNamedBackup) {
        stashPath = backupPath;
    } else {
        stashPath = [parent stringByAppendingPathComponent:
            [NSString stringWithFormat:@".%@.replace-%d-%u",
                [destinationPath lastPathComponent], (int)getpid(),
                (unsigned)arc4random()]];
    }

    /* Move the original aside first.  This works for files, non-empty
     * directories and bundles, which POSIX rename cannot overwrite in one
     * step, and keeps the original available for rollback if moving the new
     * item into place fails. */
    if (rename([destinationPath fileSystemRepresentation],
               [stashPath fileSystemRepresentation]) != 0) {
        int savedErrno = errno;
        if (backupRollbackPath != nil)
            (void)rename([backupRollbackPath fileSystemRepresentation],
                         [backupPath fileSystemRepresentation]);
        if (error != NULL)
            *error = _edenFMFSError(savedErrno, destinationPath);
        return NO;
    }

    if (rename([sourcePath fileSystemRepresentation],
               [destinationPath fileSystemRepresentation]) != 0) {
        int savedErrno = errno;
        /* Restore the original (and any pre-existing backup). */
        if (rename([stashPath fileSystemRepresentation],
                   [destinationPath fileSystemRepresentation]) == 0) {
            if (backupRollbackPath != nil)
                (void)rename([backupRollbackPath fileSystemRepresentation],
                             [backupPath fileSystemRepresentation]);
        }
        if (error != NULL)
            *error = _edenFMFSError(savedErrno, sourcePath);
        return NO;
    }

    if (backupRollbackPath != nil)
        [fm removeItemAtPath:backupRollbackPath error:NULL];
    if (useNamedBackup) {
        if (!keepBackup)
            [fm removeItemAtPath:backupPath error:NULL];
    } else {
        [fm removeItemAtPath:stashPath error:NULL];
    }
    if (resultingItemURL != NULL)
        *resultingItemURL = originalItemURL;
    return YES;
}
@end
