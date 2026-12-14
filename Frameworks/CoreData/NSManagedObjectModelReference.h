// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>

@class NSManagedObjectModel, NSDictionary, NSBundle, NSString, NSURL;

@interface NSManagedObjectModelReference : NSObject {
    NSManagedObjectModel *_resolvedModel;
    NSString *_versionChecksum;
    NSManagedObjectModel *_model;
    NSURL *_fileURL;
    NSDictionary *_versionHash;
    NSBundle *_bundle;
    NSString *_modelName;
}

@property (readonly, strong) NSManagedObjectModel *resolvedModel;
@property (readonly, strong) NSString *versionChecksum;

- (instancetype)initWithModel:(NSManagedObjectModel *)model versionChecksum:(NSString *)versionChecksum;
- (instancetype)initWithFileURL:(NSURL *)fileURL versionChecksum:(NSString *)versionChecksum;
- (instancetype)initWithEntityVersionHashes:(NSDictionary *)versionHash inBundle:(NSBundle *)bundle versionChecksum:(NSString *)versionChecksum;
- (instancetype)initWithName:(NSString *)modelName inBundle:(NSBundle *)bundle versionChecksum:(NSString *)versionChecksum;

@end
