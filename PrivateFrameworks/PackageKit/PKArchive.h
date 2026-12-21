/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKArchive.h -- Flat .pkg / .mpkg XAR archive reader & flattener over libxar.1.dylib.
 */

#ifndef _PACKAGEKIT_PKARCHIVE_H
#define _PACKAGEKIT_PKARCHIVE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface PKArchive : NSObject

@property (nonatomic, readonly, copy) NSString *archivePath;
@property (nonatomic, readonly) BOOL isDistributionPackage;

+ (nullable instancetype)archiveWithPath:(NSString *)path error:(NSError * _Nullable * _Nullable)error;
- (nullable instancetype)initWithPath:(NSString *)path error:(NSError * _Nullable * _Nullable)error;

- (NSArray *)allEntries;
- (BOOL)hasEntry:(NSString *)entryPath;
- (nullable NSData *)dataForEntry:(NSString *)entryPath error:(NSError * _Nullable * _Nullable)error;
- (BOOL)extractEntry:(NSString *)entryPath toPath:(NSString *)destPath error:(NSError * _Nullable * _Nullable)error;
- (BOOL)extractEntry:(NSString *)entryPath toFileDescriptor:(int)fd error:(NSError * _Nullable * _Nullable)error;
- (BOOL)extractToDirectory:(NSString *)destDir error:(NSError * _Nullable * _Nullable)error;

/* Flatten an expanded directory back into a flat XAR .pkg archive. */
+ (BOOL)flattenDirectory:(NSString *)sourceDir toPath:(NSString *)destPkg error:(NSError * _Nullable * _Nullable)error;

@end

NS_ASSUME_NONNULL_END

#endif /* _PACKAGEKIT_PKARCHIVE_H */
