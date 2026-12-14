/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSMappingModel, NSManagedObjectModel, NSManagedObjectContext, NSEntityMapping, NSEntityDescription, NSManagedObject, NSURL, NSError;

@interface NSMigrationManager : NSObject {
    NSMappingModel *_mappingModel;
    NSManagedObjectModel *_sourceModel;
    NSManagedObjectModel *_destinationModel;
    NSManagedObjectContext *_sourceContext;
    NSManagedObjectContext *_destinationContext;
    NSMutableDictionary *_migrationAssociations;
    NSEntityMapping *_currentEntityMapping;
    NSDictionary *_userInfo;
    NSError *_cancellationError;
    BOOL _usesStoreSpecificMigrationManager;
    float _migrationProgress;
}

- (instancetype)initWithSourceModel:(NSManagedObjectModel *)sourceModel destinationModel:(NSManagedObjectModel *)destinationModel;

- (BOOL)migrateStoreFromURL:(NSURL *)sourceURL
                      type:(NSString *)sStoreType
                   options:(NSDictionary *)sOptions
          withMappingModel:(NSMappingModel *)mappings
        toDestinationURL:(NSURL *)dURL
         destinationType:(NSString *)dStoreType
      destinationOptions:(NSDictionary *)dOptions
                     error:(NSError **)error;

- (void)reset;

- (BOOL)usesStoreSpecificMigrationManager;
- (void)setUsesStoreSpecificMigrationManager:(BOOL)value;

- (NSMappingModel *)mappingModel;
- (NSManagedObjectModel *)sourceModel;
- (NSManagedObjectModel *)destinationModel;
- (NSManagedObjectContext *)sourceContext;
- (NSManagedObjectContext *)destinationContext;

- (NSEntityDescription *)sourceEntityForEntityMapping:(NSEntityMapping *)mEntity;
- (NSEntityDescription *)destinationEntityForEntityMapping:(NSEntityMapping *)mEntity;

- (void)associateSourceInstance:(NSManagedObject *)sourceInstance withDestinationInstance:(NSManagedObject *)destinationInstance forEntityMapping:(NSEntityMapping *)entityMapping;
- (NSArray *)destinationInstancesForEntityMappingNamed:(NSString *)mappingName sourceInstances:(NSArray *)sourceInstances;
- (NSArray *)sourceInstancesForEntityMappingNamed:(NSString *)mappingName destinationInstances:(NSArray *)destinationInstances;

- (NSEntityMapping *)currentEntityMapping;
- (float)migrationProgress;
- (NSDictionary *)userInfo;
- (void)setUserInfo:(NSDictionary *)value;
- (void)cancelMigrationWithError:(NSError *)error;

@end
