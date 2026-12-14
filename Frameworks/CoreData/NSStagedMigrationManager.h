// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>

@class NSArray, NSPersistentContainer, NSMigrationStage;

@interface NSStagedMigrationManager : NSObject {
    NSArray *_stages;
    NSPersistentContainer *_container;
}

@property (readonly, strong) NSArray *stages;

@property (readonly, strong, nullable) NSPersistentContainer *container;

- (instancetype)initWithMigrationStages:(NSArray *)stages;

@end
