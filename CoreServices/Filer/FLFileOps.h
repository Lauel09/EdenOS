// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLFileOps.h -- Filesystem operations, pasteboard copy/cut/paste, Trash, volume eject & LaunchServices handoff.

#import <Cocoa/Cocoa.h>
#import "FLFileModel.h"

@interface FLFileOps : NSObject

+ (BOOL)openItem:(FLFileItem *)item error:(NSError * _Nullable * _Nullable)error;
+ (BOOL)openURLAtPath:(NSString *)path error:(NSError * _Nullable * _Nullable)error;
+ (nullable NSURL *)defaultApplicationURLForItemAtPath:(NSString *)path;
+ (NSArray<NSURL *> *)applicationURLsForItemAtPath:(NSString *)path;
+ (BOOL)openItemAtPath:(NSString *)path
    withApplicationURL:(NSURL *)appURL
                 error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)createNewFolderInDirectory:(NSString *)dirPath
                          baseName:(nullable NSString *)baseName
                       createdPath:(NSString * _Nullable * _Nullable)createdPath
                             error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)renameItemAtPath:(NSString *)sourcePath
               toNewName:(NSString *)newName
                 newPath:(NSString * _Nullable * _Nullable)newPath
                   error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)duplicateItemAtPath:(NSString *)sourcePath
                    newPath:(NSString * _Nullable * _Nullable)newPath
                      error:(NSError * _Nullable * _Nullable)error;

+ (void)copyPathsToPasteboard:(NSArray<NSString *> *)paths cut:(BOOL)isCut;
+ (BOOL)hasPasteboardFiles;
+ (BOOL)pasteItemsIntoDirectory:(NSString *)destDir
                   createdPaths:(NSArray<NSString *> * _Nullable * _Nullable)createdPaths
                          error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)moveItemsAtPaths:(NSArray<NSString *> *)paths
             toDirectory:(NSString *)destDir
              movedPaths:(NSArray<NSString *> * _Nullable * _Nullable)movedPaths
                   error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)moveItemToTrash:(NSString *)sourcePath
            trashedPath:(NSString * _Nullable * _Nullable)trashedPath
                  error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)emptyTrashWithError:(NSError * _Nullable * _Nullable)error;

+ (BOOL)copyDroppedURLs:(NSArray<NSURL *> *)urls
          intoDirectory:(NSString *)destDir
            copiedPaths:(NSArray<NSString *> * _Nullable * _Nullable)copiedPaths
                  error:(NSError * _Nullable * _Nullable)error;

+ (BOOL)ejectVolumeAtPath:(NSString *)volumePath
                    error:(NSError * _Nullable * _Nullable)error;

@end
