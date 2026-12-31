/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockFileService.h -- Trash state and user-initiated file operations.
 */

#ifndef DOCK_FILE_SERVICE_H
#define DOCK_FILE_SERVICE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface DockFileService : NSObject

/* ~/.Trash (created on demand by the OS; never fabricated with a fake path). */
+ (NSString *)trashDirectoryPath;
+ (NSInteger)trashItemCount;
+ (BOOL)isTrashNonEmpty;

/* Permanently removes the contents of ~/.Trash on a background queue. */
+ (void)emptyTrashWithCompletion:(nullable void (^)(BOOL ok))completion;

/* Moves items into ~/.Trash (collision-safe names).  NSFileManager is used
 * directly instead of NSWorkspace -recycle: the latter needs Finder/Atlas
 * Apple Events that a background agent cannot rely on. */
+ (void)movePathsToTrash:(NSArray<NSString *> *)paths completion:(nullable void (^)(BOOL ok))completion;

+ (NSString *)expandTildeInPath:(NSString *)path;
+ (BOOL)fileExistsAtPath:(NSString *)path isDirectory:(BOOL *)isDirectory;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_FILE_SERVICE_H */
