/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockFileService.m -- ~/.Trash inspection and user-initiated file moves.
 *
 * All filesystem walks and mutations run on a private background queue;
 * completions are delivered on the main queue.
 */

#import "DockFileService.h"
#import <dirent.h>
#import <sys/stat.h>
#import <unistd.h>
#import <time.h>

@implementation DockFileService

+ (NSString *)trashDirectoryPath {
    NSString *path = [NSHomeDirectory() stringByAppendingPathComponent:@".Trash"];
    const char *cpath = [path fileSystemRepresentation];
    if (cpath != NULL && cpath[0] != '\0') {
        (void)mkdir(cpath, 0700);
    }
    return path;
}

+ (NSInteger)trashItemCount {
    DIR *d = opendir([[self trashDirectoryPath] fileSystemRepresentation]);
    if (d == NULL) {
        return 0;
    }
    NSInteger count = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
            continue;
        }
        count++;
    }
    closedir(d);
    return count;
}

+ (BOOL)isTrashNonEmpty {
    return [self trashItemCount] > 0;
}

+ (void)emptyTrashWithCompletion:(void (^)(BOOL ok))completion {
    void (^done)(BOOL) = completion;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *trash = [DockFileService trashDirectoryPath];
        DIR *d = opendir([trash fileSystemRepresentation]);
        BOOL ok = (d != NULL);
        if (d != NULL) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) {
                    continue;
                }
                NSString *name = [NSString stringWithUTF8String:de->d_name];
                if (name == nil) {
                    continue;
                }
                NSString *full = [trash stringByAppendingPathComponent:name];
                NSError *err = nil;
                if (![fm removeItemAtPath:full error:&err]) {
                    ok = NO;
                }
            }
            closedir(d);
        }
        if (done != nil) {
            dispatch_async(dispatch_get_main_queue(), ^{
                done(ok);
            });
        }
    });
}

/* Picks a collision-free destination name inside the Trash. */
static NSString *dock_unique_trash_destination(NSString *trash, NSString *name) {
    NSString *dest = [trash stringByAppendingPathComponent:name];
    if (![[NSFileManager defaultManager] fileExistsAtPath:dest]) {
        return dest;
    }
    NSString *base = [name stringByDeletingPathExtension];
    NSString *ext = [name pathExtension];
    for (int i = 2; i < 10000; i++) {
        NSString *candidateName = [NSString stringWithFormat:@"%@ %d%@", base, i,
                                                             ext.length > 0
                                                                 ? [@"." stringByAppendingString:ext]
                                                                 : @""];
        NSString *candidate = [trash stringByAppendingPathComponent:candidateName];
        if (![[NSFileManager defaultManager] fileExistsAtPath:candidate]) {
            return candidate;
        }
    }
    return dest;
}

+ (void)movePathsToTrash:(NSArray<NSString *> *)paths completion:(void (^)(BOOL ok))completion {
    NSArray<NSString *> *pathsCopy = [paths copy];
    void (^done)(BOOL) = completion;
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *trash = [DockFileService trashDirectoryPath];
        BOOL allOK = YES;
        if (![fm fileExistsAtPath:trash]) {
            [fm createDirectoryAtPath:trash withIntermediateDirectories:YES attributes:nil error:NULL];
        }
        for (NSString *raw in pathsCopy) {
            if (raw.length == 0) {
                allOK = NO;
                continue;
            }
            NSString *src = [raw stringByExpandingTildeInPath];
            if (![fm fileExistsAtPath:src]) {
                allOK = NO;
                continue;
            }
            NSString *dest = dock_unique_trash_destination(trash, [src lastPathComponent]);
            NSError *err = nil;
            if (![fm moveItemAtPath:src toPath:dest error:&err]) {
                /* Cross-volume fallback: copy then remove. */
                NSError *copyErr = nil;
                if ([fm copyItemAtPath:src toPath:dest error:&copyErr]) {
                    if (![fm removeItemAtPath:src error:&err]) {
                        allOK = NO;
                    }
                } else {
                    allOK = NO;
                }
            }
        }
        if (done != nil) {
            dispatch_async(dispatch_get_main_queue(), ^{
                done(allOK);
            });
        }
    });
}

+ (NSString *)expandTildeInPath:(NSString *)path {
    return path != nil ? [path stringByExpandingTildeInPath] : @"";
}

+ (BOOL)fileExistsAtPath:(NSString *)path isDirectory:(BOOL *)isDirectory {
    if (path == nil || path.length == 0) {
        if (isDirectory != NULL) *isDirectory = NO;
        return NO;
    }
    BOOL isDir = NO;
    BOOL exists = [[NSFileManager defaultManager] fileExistsAtPath:path isDirectory:&isDir];
    if (isDirectory != NULL) *isDirectory = isDir;
    return exists;
}

@end
