/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKReceipt.h -- /var/db/receipts/ receipt database reader, atomic writer & safe uninstaller.
 */

#ifndef _PACKAGEKIT_PKRECEIPT_H
#define _PACKAGEKIT_PKRECEIPT_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface PKReceipt : NSObject
@property (nonatomic, copy) NSString *packageIdentifier;
@property (nonatomic, copy) NSString *packageVersion;
@property (nonatomic, copy) NSString *packageFileName;
@property (nonatomic, copy) NSString *installPrefixPath; /* relative to volume, no leading '/' */
@property (nonatomic, copy) NSString *installProcessName;
@property (nonatomic, copy) NSString *volumePath;
@property (nonatomic, strong) NSDate *installDate;
@property (nonatomic, copy, nullable) NSArray *packageGroups;

+ (NSString *)receiptsDirectoryForVolume:(NSString *)volumePath;
+ (NSArray *)allReceiptsOnVolume:(NSString *)volumePath;
+ (nullable PKReceipt *)receiptWithIdentifier:(NSString *)identifier
                                     onVolume:(NSString *)volumePath;

- (BOOL)writeAtomicallyWithBomAtPath:(nullable NSString *)bomSourcePath
                   stagedPayloadRoot:(nullable NSString *)stagedRoot
                               error:(NSError * _Nullable * _Nullable)error;

- (nullable NSArray *)bomPathsOnlyFiles:(BOOL)onlyFiles
                                           onlyDirs:(BOOL)onlyDirs
                                              error:(NSError * _Nullable * _Nullable)error;

/* Homebrew Cask / Apple pkgutil --pkg-info-plist dictionary */
- (NSDictionary *)pkgutilInfoDictionary;

+ (BOOL)forgetReceiptWithIdentifier:(NSString *)identifier
                           onVolume:(NSString *)volumePath
                              error:(NSError * _Nullable * _Nullable)error;

/* EdenOS safe uninstall: never removes files or dirs claimed by any other receipt. */
+ (BOOL)uninstallReceiptWithIdentifier:(NSString *)identifier
                              onVolume:(NSString *)volumePath
                          removedCount:(NSUInteger * _Nullable)removedCount
                                 error:(NSError * _Nullable * _Nullable)error;

@end

NS_ASSUME_NONNULL_END

#endif /* _PACKAGEKIT_PKRECEIPT_H */
