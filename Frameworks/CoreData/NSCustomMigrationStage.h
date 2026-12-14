// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSMigrationStage.h>

@class NSManagedObjectModelReference, NSStagedMigrationManager, NSError;

@interface NSCustomMigrationStage : NSMigrationStage {
    NSManagedObjectModelReference *_currentModel;
    NSManagedObjectModelReference *_nextModel;
    BOOL (^_willMigrateHandler)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **);
    BOOL (^_didMigrateHandler)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **);
}

@property (readonly, strong) NSManagedObjectModelReference *currentModel;
@property (readonly, strong) NSManagedObjectModelReference *nextModel;

@property (copy) BOOL (^willMigrateHandler)(NSStagedMigrationManager *migrationManager, NSCustomMigrationStage *migrationStage, NSError **outError);
@property (copy) BOOL (^didMigrateHandler)(NSStagedMigrationManager *migrationManager, NSCustomMigrationStage *migrationStage, NSError **outError);

- (instancetype)initWithCurrentModelReference:(NSManagedObjectModelReference *)currentModel nextModelReference:(NSManagedObjectModelReference *)nextModel;

@end
