// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLFileOps.m -- Filesystem operations, pasteboard copy/cut/paste, Trash, volume eject & LaunchServices handoff.

#import "FLFileOps.h"
#import <CoreServices/CoreServices.h>
#include <sys/mount.h>
#include <errno.h>

extern OSStatus LSOpenCFURLRef(CFURLRef inURL, CFURLRef *outLaunchedURL);

static NSString *const FLPasteboardCutType = @"org.edenos.filer.cut-operation";

static BOOL gLastPasteboardWasCut = NO;
static NSArray<NSString *> *gFallbackClipboardPaths = nil;

static NSString *FLUniqueTargetPath(NSString *destDir, NSString *desiredName) {
    NSFileManager *fm = [NSFileManager defaultManager];
    NSString *candidate = [destDir stringByAppendingPathComponent:desiredName];
    if (![fm fileExistsAtPath:candidate]) {
        return candidate;
    }

    NSString *ext = [desiredName pathExtension];
    NSString *stem = (ext.length > 0) ? [desiredName stringByDeletingPathExtension] : desiredName;

    for (NSUInteger idx = 2; idx < 10000; idx++) {
        NSString *nextName = (ext.length > 0)
            ? [NSString stringWithFormat:@"%@ %lu.%@", stem, (unsigned long)idx, ext]
            : [NSString stringWithFormat:@"%@ %lu", stem, (unsigned long)idx];
        candidate = [destDir stringByAppendingPathComponent:nextName];
        if (![fm fileExistsAtPath:candidate]) {
            return candidate;
        }
    }
    return [destDir stringByAppendingPathComponent:
            [NSString stringWithFormat:@"%@-%u", desiredName, (unsigned)arc4random()]];
}

static NSError *FLMakeError(NSInteger code, NSString *message) {
    return [NSError errorWithDomain:@"org.edenos.Filer"
                               code:code
                           userInfo:@{ NSLocalizedDescriptionKey: message ?: @"Operation failed" }];
}

@implementation FLFileOps

+ (BOOL)openItem:(FLFileItem *)item error:(NSError * _Nullable * _Nullable)error {
    if (!item || item.path.length == 0) {
        if (error) *error = FLMakeError(1, @"No item specified.");
        return NO;
    }
    return [self openURLAtPath:item.path error:error];
}

+ (BOOL)openURLAtPath:(NSString *)path error:(NSError * _Nullable * _Nullable)error {
    if (!path || path.length == 0) {
        if (error) *error = FLMakeError(1, @"Invalid path.");
        return NO;
    }
    NSURL *fileURL = [NSURL fileURLWithPath:path];
    CFURLRef cfURL = (__bridge CFURLRef)fileURL;
    OSStatus status = LSOpenCFURLRef(cfURL, NULL);
    if (status == noErr) {
        return YES;
    }
    if ([[NSWorkspace sharedWorkspace] openURL:fileURL]) {
        return YES;
    }
    if (error) {
        *error = FLMakeError((NSInteger)status,
                             [NSString stringWithFormat:@"Could not open \"%@\" (status %d).",
                              [path lastPathComponent], (int)status]);
    }
    return NO;
}

+ (BOOL)createNewFolderInDirectory:(NSString *)dirPath
                          baseName:(nullable NSString *)baseName
                       createdPath:(NSString * _Nullable * _Nullable)createdPath
                             error:(NSError * _Nullable * _Nullable)error {
    if (!dirPath || dirPath.length == 0) {
        if (error) *error = FLMakeError(2, @"Target directory is empty.");
        return NO;
    }
    NSString *name = (baseName.length > 0) ? baseName : @"untitled folder";
    NSString *target = FLUniqueTargetPath(dirPath, name);
    NSFileManager *fm = [NSFileManager defaultManager];
    BOOL ok = [fm createDirectoryAtPath:target
            withIntermediateDirectories:NO
                             attributes:nil
                                  error:error];
    if (ok && createdPath) {
        *createdPath = target;
    }
    return ok;
}

+ (BOOL)renameItemAtPath:(NSString *)sourcePath
               toNewName:(NSString *)newName
                 newPath:(NSString * _Nullable * _Nullable)newPath
                   error:(NSError * _Nullable * _Nullable)error {
    NSString *trimmed = [newName stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (!sourcePath || sourcePath.length == 0 || trimmed.length == 0) {
        if (error) *error = FLMakeError(3, @"Name cannot be empty.");
        return NO;
    }
    if ([trimmed containsString:@"/"]) {
        if (error) *error = FLMakeError(4, @"File names cannot contain '/'.");
        return NO;
    }
    NSString *parent = [sourcePath stringByDeletingLastPathComponent];
    NSString *target = [parent stringByAppendingPathComponent:trimmed];
    if ([target isEqualToString:sourcePath]) {
        if (newPath) *newPath = target;
        return YES;
    }
    NSFileManager *fm = [NSFileManager defaultManager];
    if ([fm fileExistsAtPath:target]) {
        if (error) {
            *error = FLMakeError(5, [NSString stringWithFormat:@"An item named \"%@\" already exists.", trimmed]);
        }
        return NO;
    }
    BOOL ok = [fm moveItemAtPath:sourcePath toPath:target error:error];
    if (ok && newPath) {
        *newPath = target;
    }
    return ok;
}

+ (BOOL)duplicateItemAtPath:(NSString *)sourcePath
                    newPath:(NSString * _Nullable * _Nullable)newPath
                      error:(NSError * _Nullable * _Nullable)error {
    if (!sourcePath || sourcePath.length == 0) {
        if (error) *error = FLMakeError(6, @"No item to duplicate.");
        return NO;
    }
    NSString *parent = [sourcePath stringByDeletingLastPathComponent];
    NSString *name = [sourcePath lastPathComponent];
    NSString *ext = [name pathExtension];
    NSString *stem = (ext.length > 0) ? [name stringByDeletingPathExtension] : name;
    NSString *copyBase = (ext.length > 0)
        ? [NSString stringWithFormat:@"%@ copy.%@", stem, ext]
        : [NSString stringWithFormat:@"%@ copy", stem];

    NSString *target = FLUniqueTargetPath(parent, copyBase);
    BOOL ok = [[NSFileManager defaultManager] copyItemAtPath:sourcePath toPath:target error:error];
    if (ok && newPath) {
        *newPath = target;
    }
    return ok;
}

+ (void)copyPathsToPasteboard:(NSArray<NSString *> *)paths cut:(BOOL)isCut {
    if (!paths || paths.count == 0) return;

    gLastPasteboardWasCut = isCut;
    gFallbackClipboardPaths = [paths copy];

    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    [pb clearContents];

    NSMutableArray<NSURL *> *urls = [NSMutableArray arrayWithCapacity:paths.count];
    NSMutableArray<NSString *> *urlStrings = [NSMutableArray arrayWithCapacity:paths.count];
    for (NSString *p in paths) {
        NSURL *u = [NSURL fileURLWithPath:p];
        if (u) {
            [urls addObject:u];
            [urlStrings addObject:[u absoluteString]];
        }
    }

    if ([pb respondsToSelector:@selector(writeObjects:)]) {
        [pb writeObjects:urls];
    }
    if (urlStrings.count > 0) {
        [pb setString:urlStrings[0] forType:NSPasteboardTypeFileURL];
    }
    if (isCut) {
        [pb setString:@"1" forType:FLPasteboardCutType];
    }
}

+ (NSArray<NSString *> *)_pasteboardFilePaths:(BOOL *)outIsCut {
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    NSMutableArray<NSString *> *paths = [NSMutableArray array];

    if ([pb respondsToSelector:@selector(readObjectsForClasses:options:)]) {
        NSArray *objs = [pb readObjectsForClasses:@[[NSURL class]] options:nil];
        for (id obj in objs) {
            if ([obj isKindOfClass:[NSURL class]] && [(NSURL *)obj isFileURL]) {
                NSString *p = [(NSURL *)obj path];
                if (p.length > 0) [paths addObject:p];
            }
        }
    }
    if (paths.count == 0) {
        NSString *uStr = [pb stringForType:NSPasteboardTypeFileURL];
        if (uStr.length > 0) {
            NSURL *u = [NSURL URLWithString:uStr];
            if (u && [u isFileURL] && u.path.length > 0) {
                [paths addObject:u.path];
            } else if ([uStr hasPrefix:@"/"]) {
                [paths addObject:uStr];
            }
        }
    }
    if (paths.count == 0 && gFallbackClipboardPaths.count > 0) {
        [paths addObjectsFromArray:gFallbackClipboardPaths];
    }

    BOOL cut = gLastPasteboardWasCut;
    NSString *cutFlag = [pb stringForType:FLPasteboardCutType];
    if ([cutFlag isEqualToString:@"1"]) cut = YES;
    if (outIsCut) *outIsCut = cut;
    return paths;
}

+ (BOOL)hasPasteboardFiles {
    return ([self _pasteboardFilePaths:NULL].count > 0);
}

+ (BOOL)pasteItemsIntoDirectory:(NSString *)destDir
                   createdPaths:(NSArray<NSString *> * _Nullable * _Nullable)createdPaths
                          error:(NSError * _Nullable * _Nullable)error {
    BOOL isCut = NO;
    NSArray<NSString *> *srcPaths = [self _pasteboardFilePaths:&isCut];
    if (srcPaths.count == 0) {
        if (error) *error = FLMakeError(7, @"Clipboard does not contain any files.");
        return NO;
    }

    NSFileManager *fm = [NSFileManager defaultManager];
    NSMutableArray<NSString *> *outPaths = [NSMutableArray arrayWithCapacity:srcPaths.count];
    for (NSString *src in srcPaths) {
        if (![fm fileExistsAtPath:src]) continue;
        NSString *baseName = [src lastPathComponent];
        NSString *target = FLUniqueTargetPath(destDir, baseName);
        BOOL ok = NO;
        if (isCut) {
            ok = [fm moveItemAtPath:src toPath:target error:error];
        } else {
            ok = [fm copyItemAtPath:src toPath:target error:error];
        }
        if (!ok) return NO;
        [outPaths addObject:target];
    }

    if (isCut) {
        gLastPasteboardWasCut = NO;
        gFallbackClipboardPaths = nil;
    }
    if (createdPaths) {
        *createdPaths = outPaths;
    }
    return outPaths.count > 0;
}

+ (BOOL)moveItemToTrash:(NSString *)sourcePath
            trashedPath:(NSString * _Nullable * _Nullable)trashedPath
                  error:(NSError * _Nullable * _Nullable)error {
    if (!sourcePath || sourcePath.length == 0) {
        if (error) *error = FLMakeError(8, @"No item selected to move to Trash.");
        return NO;
    }
    NSString *trashDir = [FLFileModel trashDirectory];
    NSFileManager *fm = [NSFileManager defaultManager];

    /* If already inside Trash, permanently delete */
    NSString *stdSrc = [sourcePath stringByStandardizingPath];
    NSString *stdTrash = [trashDir stringByStandardizingPath];
    if ([[stdSrc stringByDeletingLastPathComponent] isEqualToString:stdTrash]) {
        BOOL ok = [fm removeItemAtPath:sourcePath error:error];
        if (ok && trashedPath) *trashedPath = nil;
        return ok;
    }

    NSString *target = FLUniqueTargetPath(trashDir, [sourcePath lastPathComponent]);
    BOOL ok = [fm moveItemAtPath:sourcePath toPath:target error:error];
    if (!ok) {
        /* Cross-device fallback: copy then remove */
        NSError *copyErr = nil;
        if ([fm copyItemAtPath:sourcePath toPath:target error:&copyErr]) {
            ok = [fm removeItemAtPath:sourcePath error:error];
        } else if (error) {
            *error = copyErr;
        }
    }
    if (ok && trashedPath) {
        *trashedPath = target;
    }
    return ok;
}

+ (BOOL)emptyTrashWithError:(NSError * _Nullable * _Nullable)error {
    NSString *trashDir = [FLFileModel trashDirectory];
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray<NSString *> *items = [fm contentsOfDirectoryAtPath:trashDir error:error];
    if (!items) return NO;

    for (NSString *name in items) {
        NSString *p = [trashDir stringByAppendingPathComponent:name];
        if (![fm removeItemAtPath:p error:error]) {
            return NO;
        }
    }
    return YES;
}

+ (BOOL)copyDroppedURLs:(NSArray<NSURL *> *)urls
          intoDirectory:(NSString *)destDir
            copiedPaths:(NSArray<NSString *> * _Nullable * _Nullable)copiedPaths
                  error:(NSError * _Nullable * _Nullable)error {
    if (!urls || urls.count == 0 || !destDir || destDir.length == 0) return NO;

    NSFileManager *fm = [NSFileManager defaultManager];
    NSMutableArray<NSString *> *copied = [NSMutableArray array];
    for (NSURL *url in urls) {
        if (![url isFileURL]) continue;
        NSString *src = [url path];
        if (!src || src.length == 0) continue;
        NSString *name = [src lastPathComponent];
        NSString *target = nil;

        /* Replacing an existing .app bundle in /Applications matches macOS Finder drag-install UX */
        if ([[name lowercaseString] hasSuffix:@".app"] && [destDir isEqualToString:@"/Applications"]) {
            target = [destDir stringByAppendingPathComponent:name];
            if ([fm fileExistsAtPath:target] && ![target isEqualToString:src]) {
                [fm removeItemAtPath:target error:nil];
            }
        } else {
            target = FLUniqueTargetPath(destDir, name);
        }

        if ([target isEqualToString:src]) continue;
        if (![fm copyItemAtPath:src toPath:target error:error]) {
            return NO;
        }
        [copied addObject:target];
    }

    if (copiedPaths) *copiedPaths = copied;
    return copied.count > 0;
}

+ (BOOL)ejectVolumeAtPath:(NSString *)volumePath
                    error:(NSError * _Nullable * _Nullable)error {
    if (!volumePath || volumePath.length == 0 || [volumePath isEqualToString:@"/"]) {
        if (error) *error = FLMakeError(9, @"Cannot eject the startup volume.");
        return NO;
    }
    if (unmount([volumePath fileSystemRepresentation], 0) == 0) {
        return YES;
    }

    /* Fallback to hdiutil detach for mounted DMG images */
    @try {
        NSTask *task = [[NSTask alloc] init];
        [task setLaunchPath:@"/usr/bin/hdiutil"];
        [task setArguments:@[@"detach", volumePath]];
        [task launch];
        [task waitUntilExit];
        if ([task terminationStatus] == 0) {
            return YES;
        }
    } @catch (NSException *ex) {
        (void)ex;
    }

    if (error) {
        *error = FLMakeError(errno,
                             [NSString stringWithFormat:@"Could not eject \"%@\": %s",
                              [volumePath lastPathComponent], strerror(errno)]);
    }
    return NO;
}

@end
