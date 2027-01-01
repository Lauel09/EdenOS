/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockStackScanner.h -- background directory scan for folder tiles.
 *
 * Sort arrangements: 1 name, 2 date added, 3 date modified, 4 date created,
 * 5 kind.  Completion runs on the main queue.
 */

#ifndef DOCK_STACK_SCANNER_H
#define DOCK_STACK_SCANNER_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface DockStackEntry : NSObject
@property (nonatomic, copy) NSString *name;
@property (nonatomic, copy) NSString *path;
@property (nonatomic) BOOL isDirectory;
@property (nonatomic) BOOL isApplication;
@property (nonatomic) double modified;
@property (nonatomic) double created;
@end

@interface DockStackScanner : NSObject

/* Returns at most `maxItems` sorted entries; `hasMore` reports whether the
 * folder contained more items than the returned slice. */
+ (void)scanFolderAtPath:(NSString *)path
             arrangement:(NSInteger)arrangement
                maxItems:(NSInteger)maxItems
              completion:(void (^)(NSArray<DockStackEntry *> *entries, BOOL hasMore))completion;

/* Recursive item count used to pick automatic fan vs grid presentation. */
+ (NSInteger)itemCountForFolderAtPath:(NSString *)path;

/* Convenience synchronous variant for small directories (call off-main). */
+ (NSArray<DockStackEntry *> *)scanFolderSync:(NSString *)path
                                  arrangement:(NSInteger)arrangement
                                     maxItems:(NSInteger)maxItems
                                      hasMore:(BOOL *)hasMore;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_STACK_SCANNER_H */
