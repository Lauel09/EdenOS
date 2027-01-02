/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/NSFileManager.h>
#import <Foundation/NSError.h>
#import <Foundation/FoundationErrors.h>
#import <Foundation/NSThread.h>
#import <Foundation/NSRaise.h>
#import <Foundation/NSNumber.h>
#import <Foundation/NSData.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSConcreteDirectoryEnumerator.h>
#import <Foundation/NSBundle.h>
#import <Foundation/NSURL.h>
#import <Foundation/NSPathUtilities.h>
#import <objc/runtime.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef NSItemReplacementDirectory
#define NSItemReplacementDirectory ((NSSearchPathDirectory)99)
#endif

@interface NSURL (EdenUbiquityResourceLookup)
- (BOOL)getResourceValue:(id *)value forKey:(NSString *)key error:(NSError **)error;
@end
extern NSString *const NSURLIsUbiquitousItemKey;

NSString * const NSFileType = @"NSFileType";
NSString * const NSFileTypeRegular = @"NSFileTypeRegular";
NSString * const NSFileTypeDirectory = @"NSFileTypeDirectory";
NSString * const NSFileTypeSymbolicLink = @"NSFileTypeSymbolicLink";
NSString * const NSFileTypeCharacterSpecial = @"NSFileTypeCharacterSpecial";
NSString * const NSFileTypeBlockSpecial = @"NSFileTypeBlockSpecial";
NSString * const NSFileTypeFIFO = @"NSFileTypeFIFO";
NSString * const NSFileTypeSocket = @"NSFileTypeSocket";
NSString * const NSFileTypeUnknown = @"NSFileTypeUnknown";

NSString * const NSFileSize = @"NSFileSize";
NSString * const NSFileCreationDate = @"NSFileCreationDate";
NSString * const NSFileModificationDate = @"NSFileModificationDate";
NSString * const NSFileOwnerAccountName = @"NSFileOwnerAccountName";
NSString * const NSFileGroupOwnerAccountName = @"NSFileGroupOwnerAccountName";

NSString * const NSFileReferenceCount = @"NSFileReferenceCount";
NSString * const NSFileIdentifier = @"NSFileIdentifier";
NSString * const NSFileDeviceIdentifier = @"NSFileDeviceIdentifier";
NSString * const NSFilePosixPermissions = @"NSFilePosixPermissions";
NSString * const NSFileHFSCreatorCode = @"NSFileHFSCreatorCode";
NSString * const NSFileHFSTypeCode = @"NSFileHFSTypeCode";

NSString * const NSFileSystemNumber=@"NSFileSystemNumber";
NSString * const NSFileSystemSize=@"NSFileSystemSize";
NSString * const NSFileSystemFreeSize=@"NSFileSystemFreeSize";

@implementation NSFileManager

+(id)allocWithZone:(NSZone *)zone {
   if (self == [NSFileManager class]) {
    Class concrete = objc_lookUpClass("NSFileManager_posix");
    if (concrete != Nil)
     return NSAllocateObject(concrete, 0, zone);
   }
   return NSAllocateObject(self, 0, zone);
}

+(NSFileManager *)defaultManager {
   return NSThreadSharedInstance(@"NSFileManager");
}

-delegate {
   //NSUnimplementedMethod();
   return 0;
}
-(void)setDelegate:delegate {
   //NSUnimplementedMethod();
}

static void _edenSetUnimplementedFileError(NSError **error, BOOL writing) {
   if (error != NULL) {
      *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                   code:writing ? NSFileWriteUnknownError : NSFileReadUnknownError
                               userInfo:nil];
   }
}

-(NSDictionary *)attributesOfFileSystemForPath:(NSString *)path error:(NSError **)errorp {
   _edenSetUnimplementedFileError(errorp, NO);
   return nil;
}
-(NSDictionary *)attributesOfItemAtPath:(NSString *)path error:(NSError **)error {
   _edenSetUnimplementedFileError(error, NO);
   return nil;
}
-(BOOL)changeCurrentDirectoryPath:(NSString *)path {
   //NSUnimplementedMethod();
   return 0;
}
-(NSArray *)componentsToDisplayForPath:(NSString *)path {
   //NSUnimplementedMethod();
   return 0;
}
-(BOOL)contentsEqualAtPath:(NSString *)path1 andPath:(NSString *)path2 {
   //NSUnimplementedMethod();
   return 0;
}
-(NSArray *)contentsOfDirectoryAtPath:(NSString *)path error:(NSError **)error {
   _edenSetUnimplementedFileError(error, NO);
   return nil;
}
-(NSArray *)contentsOfDirectoryAtURL:(NSURL *)url includingPropertiesForKeys:(NSArray *)keys options:(NSDirectoryEnumerationOptions)mask error:(NSError **)error {
   _edenSetUnimplementedFileError(error, NO);
   return nil;
}
-(BOOL)copyItemAtPath:(NSString *)fromPath toPath:(NSString *)toPath error:(NSError **)error {
   _edenSetUnimplementedFileError(error, YES);
   return NO;
}
-(NSString *)destinationOfSymbolicLinkAtPath:(NSString *)path error:(NSError **)error {
   _edenSetUnimplementedFileError(error, NO);
   return nil;
}

-(NSString *)displayNameAtPath:(NSString *)path {
   NSBundle *bundle=[NSBundle bundleWithPath:path];
   NSString *name=nil;
   if(bundle) {
    NSDictionary *localizedInfo=[bundle localizedInfoDictionary];
    name=[localizedInfo objectForKey:@"CFBundleDisplayName"];
    if(!name)
     name=[localizedInfo objectForKey:@"CFBundleName"];
   }
   if(!name)
    name=[path lastPathComponent];
   return name;
}

-(NSDictionary *)fileSystemAttributesAtPath:(NSString *)path
{
	return [self attributesOfFileSystemForPath: path error: NULL];
}

-(BOOL)isDeletableFileAtPath:(NSString *)path {
   //NSUnimplementedMethod();
   return 0;
}

-(BOOL)linkItemAtPath:(NSString *)fromPath toPath:(NSString *)toPath error:(NSError **)error {
   _edenSetUnimplementedFileError(error, YES);
   return NO;
}
-(BOOL)linkPath:(NSString *)source toPath:(NSString *)destination handler:handler {
   //NSUnimplementedMethod();
   return 0;
}
-(BOOL)moveItemAtPath:(NSString *)fromPath toPath:(NSString *)toPath error:(NSError **)error {
   _edenSetUnimplementedFileError(error, YES);
   return NO;
}
-(BOOL)removeItemAtPath:(NSString *)path error:(NSError **)error {
   _edenSetUnimplementedFileError(error, YES);
   return NO;
}

-(BOOL)removeItemAtURL:(NSURL *)url error:(NSError **)error {
    // Default to the AtPath implementation
    return [self removeItemAtPath:[url path] error:error];
}

-(BOOL)moveItemAtURL:(NSURL *)url toURL:(NSURL *)dstURL error:(NSError **)error {
    // Default to the AtPath implementation
    return [self moveItemAtPath:[url path] toPath:[dstURL path] error:error];
}

-(BOOL)linkItemAtURL:(NSURL *)url toURL:(NSURL *)dstURL error:(NSError **)error {
    // Default to the AtPath implementation
    return [self linkItemAtPath:[url path] toPath:[dstURL path] error:error];
}

-(BOOL)copyItemAtURL:(NSURL *)url toURL:(NSURL *)dstURL error:(NSError **)error {
    // Default to the AtPath implementation
    return [self copyItemAtPath:[url path] toPath:[dstURL path] error:error];
}

-(BOOL)setAttributes:(NSDictionary *)attributes ofItemAtPath:(NSString *)path error:(NSError **)error {
   _edenSetUnimplementedFileError(error, YES);
   return NO;
}

-(NSString *)stringWithFileSystemRepresentation:(const char *)string length:(NSUInteger)length {
   //NSUnimplementedMethod();
   return 0;
}

-(void)_subpathsAtPath:(NSString *)path basePath:(NSString*)basePath
paths:(NSMutableArray*)paths
{
	NSArray* files = [self directoryContentsAtPath:path];

	int x; for (x = 0; x < [files count]; x++)
	{
		[paths addObject:[basePath stringByAppendingPathComponent:[files objectAtIndex:x]]];
	}

	for (x = 0; x < [files count]; x++)
	{
		BOOL isDir = NO;
		NSString* newPath = [path stringByAppendingPathComponent:[files objectAtIndex:x]];
		[self fileExistsAtPath:newPath isDirectory:&isDir];
		if (isDir)
			[self _subpathsAtPath:newPath basePath:[basePath
stringByAppendingPathComponent:[files objectAtIndex:x]] paths:paths];
	}
}

-(NSArray *)subpathsAtPath:(NSString *)path {
	NSMutableArray *result=[NSMutableArray array];

	[self _subpathsAtPath:path basePath:@"" paths:result];
	return result;
}

-(NSArray *)subpathsOfDirectoryAtPath:(NSString *)path error:(NSError **)error {
   _edenSetUnimplementedFileError(error, NO);
   return nil;
}

-(NSData *)contentsAtPath:(NSString *)path {
   return [NSData dataWithContentsOfFile:path];
}

-(BOOL)createFileAtPath:(NSString *)path contents:(NSData *)data
             attributes:(NSDictionary *)attributes {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(NSArray *)directoryContentsAtPath:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return nil;
}

-(NSDirectoryEnumerator *)enumeratorAtPath:(NSString *)path {
    // Host probe (out/F98 explore5/6): a nonexistent path yields nil;
    // an existing file yields a non-nil enumerator that yields nothing.
    if (path == nil || ![self fileExistsAtPath:path])
        return nil;
    return [[[NSConcreteDirectoryEnumerator alloc] initWithPath: path] autorelease];
}

-(NSDirectoryEnumerator *)enumeratorAtURL:(NSURL *)url includingPropertiesForKeys:(NSArray *)keys options:(NSDirectoryEnumerationOptions)mask errorHandler:(BOOL (^)(NSURL *url, NSError *error))handler {
    return [[[NSConcreteDirectoryEnumerator alloc] initWithURL: url options: mask errorHandler: handler] autorelease];
}

-(NSArray *)URLsForDirectory:(NSSearchPathDirectory)directory inDomains:(NSSearchPathDomainMask)domainMask {
    NSArray *paths = NSSearchPathForDirectoriesInDomains(directory, domainMask, YES);
    NSMutableArray *urls = [NSMutableArray arrayWithCapacity:[paths count]];
    for (NSString *path in paths) {
        NSURL *url = [NSURL fileURLWithPath:path isDirectory:YES];
        if (url != nil)
            [urls addObject:url];
    }
    return urls;
}

-(NSURL *)URLForDirectory:(NSSearchPathDirectory)directory inDomain:(NSSearchPathDomainMask)domain appropriateForURL:(NSURL *)url create:(BOOL)shouldCreate error:(NSError **)error {
    if (directory == NSItemReplacementDirectory) {
        NSString *baseDir = nil;
        if (url != nil && [url isFileURL] && [[url path] length] > 0) {
            NSString *candidate = [url path];
            struct stat st;
            if (stat([candidate fileSystemRepresentation], &st) == 0 && S_ISDIR(st.st_mode)) {
                baseDir = candidate;
            } else {
                baseDir = [candidate stringByDeletingLastPathComponent];
            }
            while ([baseDir length] > 1) {
                struct stat pst;
                if (stat([baseDir fileSystemRepresentation], &pst) == 0 &&
                    S_ISDIR(pst.st_mode) &&
                    access([baseDir fileSystemRepresentation], W_OK | X_OK) == 0) {
                    break;
                }
                NSString *parent = [baseDir stringByDeletingLastPathComponent];
                if ([parent isEqualToString:baseDir])
                    break;
                baseDir = parent;
            }
            if (access([baseDir fileSystemRepresentation], W_OK | X_OK) != 0)
                baseDir = nil;
        }
        if (baseDir == nil)
            baseDir = NSTemporaryDirectory();
        if (baseDir == nil)
            baseDir = @"/tmp";

        NSString *tmplStr = [baseDir stringByAppendingPathComponent:@".NSItemReplacement-XXXXXX"];
        char tmpl[PATH_MAX];
        if (strlcpy(tmpl, [tmplStr fileSystemRepresentation], sizeof(tmpl)) >= sizeof(tmpl)) {
            if (error != NULL)
                *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:ENAMETOOLONG userInfo:nil];
            return nil;
        }
        if (shouldCreate) {
            if (mkdtemp(tmpl) == NULL) {
                if (error != NULL)
                    *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
                return nil;
            }
            return [NSURL fileURLWithPath:[NSString stringWithUTF8String:tmpl] isDirectory:YES];
        }
        NSString *unique = [baseDir stringByAppendingPathComponent:
            [NSString stringWithFormat:@".NSItemReplacement-%d-%u", (int)getpid(), (unsigned)arc4random()]];
        return [NSURL fileURLWithPath:unique isDirectory:YES];
    }

    NSArray *urls = [self URLsForDirectory:directory inDomains:domain];
    if ([urls count] == 0) {
        if (error != NULL)
            *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
        return nil;
    }
    NSURL *result = [urls objectAtIndex:0];
    if (shouldCreate) {
        if (![self createDirectoryAtURL:result withIntermediateDirectories:YES attributes:nil error:error])
            return nil;
    }
    return result;
}

-(BOOL)createDirectoryAtPath:(NSString *)path attributes:(NSDictionary *)attributes {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)createDirectoryAtPath:(NSString *)path withIntermediateDirectories:(BOOL)intermediates attributes:(NSDictionary *)attributes error:(NSError **)error {
	BOOL result = YES;
	BOOL isDirectory = NO;
	if (intermediates) {
		NSArray *components = [path pathComponents];
		int i, count = [components count];
		for (i=1; i<=count && result; i++) {
			NSString *makePath = [NSString pathWithComponents:[components subarrayWithRange:NSMakeRange(0,i)]];
			if (![self fileExistsAtPath:makePath isDirectory:&isDirectory]) {
				result = [self createDirectoryAtPath:makePath attributes:attributes];
			}
		}
	}
	else {
		result = [self createDirectoryAtPath:path attributes:attributes];
	}
	if (!result && error != NULL) {
		int err = errno;
		if (err == EEXIST)
			*error = [NSError errorWithDomain:NSCocoaErrorDomain
			                            code:NSFileWriteFileExistsError userInfo:nil];
		else
			*error = [NSError errorWithDomain:NSPOSIXErrorDomain code:err userInfo:nil];
	}
	return result;
}

-(BOOL)createDirectoryAtURL:(NSURL *)url withIntermediateDirectories:(BOOL)intermediates attributes:(NSDictionary *)attributes error:(NSError **)error
{
    return [self createDirectoryAtPath:[url path] withIntermediateDirectories:intermediates attributes:attributes error:error];
}

-(BOOL)createSymbolicLinkAtPath:(NSString *)path pathContent:(NSString *)destination {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)createSymbolicLinkAtPath:(NSString *)path withDestinationPath:(NSString *)destPath error:(NSError **)error {
   _edenSetUnimplementedFileError(error, YES);
   return NO;
}

-(NSString *)pathContentOfSymbolicLinkAtPath:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)fileExistsAtPath:(NSString *)path {
   BOOL foo = NO;
   return [self fileExistsAtPath:path isDirectory:&foo];
}

-(BOOL)fileExistsAtPath:(NSString *)path isDirectory:(BOOL *)isDirectory {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)removeFileAtPath:(NSString *)path handler:handler {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)movePath:(NSString *)src toPath:(NSString *)dest handler:handler {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)copyPath:(NSString *)src toPath:(NSString *)dest handler:handler {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(NSString *)currentDirectoryPath {
   //NSInvalidAbstractInvocation();
   return nil;
}

-(NSDictionary *)fileAttributesAtPath:(NSString *)path traverseLink:(BOOL)traverse {
   //NSInvalidAbstractInvocation();
   return nil;
}

-(BOOL)isReadableFileAtPath:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)isWritableFileAtPath:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)isExecutableFileAtPath:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return NO;
}

-(BOOL)changeFileAttributes:(NSDictionary *)attributes atPath:(NSString *)path {
    return [self setAttributes:(NSDictionary *)attributes ofItemAtPath:(NSString *)path error:NULL];
}

-(const char *)fileSystemRepresentationWithPath:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return NULL;
}

-(const uint16_t *)fileSystemRepresentationWithPathW:(NSString *)path {
   //NSInvalidAbstractInvocation();
   return NULL;
}

-(id)ubiquityIdentityToken {
   return nil;
}

static void _edenSetUbiquityUnsupportedError(NSError **error) {
   if (error != NULL) {
      *error = [NSError errorWithDomain:NSCocoaErrorDomain
                                   code:NSFileWriteUnsupportedSchemeError
                               userInfo:[NSDictionary dictionaryWithObject:@"iCloud ubiquity is not available"
                                                                    forKey:NSLocalizedDescriptionKey]];
   }
}

-(BOOL)setUbiquitous:(BOOL)flag itemAtURL:(NSURL *)url destinationURL:(NSURL *)destinationURL error:(NSError **)error {
   (void)flag; (void)url; (void)destinationURL;
   _edenSetUbiquityUnsupportedError(error);
   return NO;
}

-(BOOL)isUbiquitousItemAtURL:(NSURL *)url {
   id value = nil;
   if (url == nil ||
       ![url getResourceValue:&value forKey:NSURLIsUbiquitousItemKey error:NULL])
      return NO;
   return [value isKindOfClass:[NSNumber class]] && [value boolValue];
}

-(BOOL)startDownloadingUbiquitousItemAtURL:(NSURL *)url error:(NSError **)error {
   (void)url;
   _edenSetUbiquityUnsupportedError(error);
   return NO;
}

-(BOOL)evictUbiquitousItemAtURL:(NSURL *)url error:(NSError **)error {
   (void)url;
   _edenSetUbiquityUnsupportedError(error);
   return NO;
}

-(NSURL *)URLForUbiquityContainerIdentifier:(NSString *)containerIdentifier {
   if (containerIdentifier == nil || [containerIdentifier length] == 0)
      return nil;
   NSString *containerPath = [[NSHomeDirectory()
       stringByAppendingPathComponent:@"Library/Mobile Documents"]
       stringByAppendingPathComponent:containerIdentifier];
   BOOL isDirectory = NO;
   if ([self fileExistsAtPath:containerPath isDirectory:&isDirectory] && isDirectory)
      return [NSURL fileURLWithPath:containerPath isDirectory:YES];
   return nil;
}

-(NSURL *)URLForPublishingUbiquitousItemAtURL:(NSURL *)url expirationDate:(NSDate **)outDate error:(NSError **)error {
   (void)url;
   if (outDate != NULL) *outDate = nil;
   _edenSetUbiquityUnsupportedError(error);
   return nil;
}


@end

@implementation NSDictionary(NSFileAttributes)

-(NSDate *)fileModificationDate {
   return [self objectForKey:NSFileModificationDate];
}

-(NSUInteger)filePosixPermissions {
   return [[self objectForKey:NSFilePosixPermissions] unsignedIntegerValue];
}

-(NSString *)fileOwnerAccountName {
   return [self objectForKey:NSFileOwnerAccountName];
}

-(NSString *)fileGroupOwnerAccountName {
   return [self objectForKey:NSFileGroupOwnerAccountName];
}

-(NSString *)fileType {
   return [self objectForKey:NSFileType];
}

-(uint64_t)fileSize {
   return [[self objectForKey:NSFileSize] longLongValue];
}

-(NSInteger)fileSystemNumber {
   return [[self objectForKey:NSFileSystemNumber] integerValue];
}

-(NSUInteger)fileSystemFileNumber {
   return [[self objectForKey:NSFileSystemFileNumber] unsignedIntegerValue];
}

-(BOOL)fileExtensionHidden {
   return [[self objectForKey:NSFileExtensionHidden] boolValue];
}

-(OSType)fileHFSCreatorCode {
   return [[self objectForKey:NSFileHFSCreatorCode] unsignedLongValue];
}

-(OSType)fileHFSTypeCode {
   return [[self objectForKey:NSFileHFSTypeCode] unsignedLongValue];
}

-(BOOL)fileIsImmutable {
   return [[self objectForKey:NSFileImmutable] boolValue];
}

-(BOOL)fileIsAppendOnly {
   return [[self objectForKey:NSFileAppendOnly] boolValue];
}

-(NSDate *)fileCreationDate {
   return [self objectForKey:NSFileCreationDate];
}

-(NSNumber *)fileOwnerAccountID {
   return [self objectForKey:NSFileOwnerAccountID];
}

-(NSNumber *)fileGroupOwnerAccountID {
   return [self objectForKey:NSFileGroupOwnerAccountID];
}

@end
