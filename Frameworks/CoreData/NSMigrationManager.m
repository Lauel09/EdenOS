/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSMigrationManager.h>
#import <CoreData/NSMappingModel.h>
#import <CoreData/NSEntityMapping.h>
#import <CoreData/NSEntityMigrationPolicy.h>
#import <CoreData/NSManagedObjectModel.h>
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSManagedObjectID.h>
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSPersistentStoreCoordinator.h>
#import <CoreData/NSPersistentStore.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/CoreDataErrors.h>
#import <Foundation/NSRaise.h>

@implementation NSMigrationManager

- (instancetype)initWithSourceModel:(NSManagedObjectModel *)sourceModel destinationModel:(NSManagedObjectModel *)destinationModel {
    _sourceModel = [sourceModel retain];
    _destinationModel = [destinationModel retain];
    _migrationAssociations = [[NSMutableDictionary alloc] init];
    return self;
}

- (void)dealloc {
    [_mappingModel release];
    [_sourceModel release];
    [_destinationModel release];
    [_sourceContext release];
    [_destinationContext release];
    [_migrationAssociations release];
    [_userInfo release];
    [_cancellationError release];
    [super dealloc];
}

- (void)reset {
    [_migrationAssociations removeAllObjects];
}

- (BOOL)usesStoreSpecificMigrationManager { return _usesStoreSpecificMigrationManager; }
- (void)setUsesStoreSpecificMigrationManager:(BOOL)value { _usesStoreSpecificMigrationManager=value; }

- (NSMappingModel *)mappingModel { return _mappingModel; }
- (NSManagedObjectModel *)sourceModel { return _sourceModel; }
- (NSManagedObjectModel *)destinationModel { return _destinationModel; }
- (NSManagedObjectContext *)sourceContext { return _sourceContext; }
- (NSManagedObjectContext *)destinationContext { return _destinationContext; }
- (NSEntityMapping *)currentEntityMapping { return _currentEntityMapping; }
- (float)migrationProgress { return _migrationProgress; }
- (NSDictionary *)userInfo { return _userInfo; }
- (void)setUserInfo:(NSDictionary *)value { value=[value copy]; [_userInfo release]; _userInfo=value; }

- (void)cancelMigrationWithError:(NSError *)error {
    error=[error retain];
    [_cancellationError release];
    _cancellationError=error;
}

- (NSEntityDescription *)sourceEntityForEntityMapping:(NSEntityMapping *)mEntity {
    NSString *name=[mEntity sourceEntityName];
    return name ? [[_sourceModel entitiesByName] objectForKey:name] : nil;
}

- (NSEntityDescription *)destinationEntityForEntityMapping:(NSEntityMapping *)mEntity {
    NSString *name=[mEntity destinationEntityName];
    return name ? [[_destinationModel entitiesByName] objectForKey:name] : nil;
}

- (NSMutableDictionary *)_associationsForMapping:(NSEntityMapping *)mapping {
    NSString *name=[mapping name];
    NSMutableDictionary *result=[_migrationAssociations objectForKey:name];

    if(result == nil) {
        result=[NSMutableDictionary dictionary];
        [_migrationAssociations setObject:result forKey:name];
    }
    return result;
}

- (void)associateSourceInstance:(NSManagedObject *)sourceInstance withDestinationInstance:(NSManagedObject *)destinationInstance forEntityMapping:(NSEntityMapping *)entityMapping {
    NSMutableDictionary *associations=[self _associationsForMapping:entityMapping];
    NSManagedObjectID   *key=[sourceInstance objectID];
    NSMutableArray      *destinations=[associations objectForKey:key];

    if(destinations == nil) {
        destinations=[NSMutableArray array];
        [associations setObject:destinations forKey:key];
    }
    if(destinationInstance != nil && ![destinations containsObject:destinationInstance])
        [destinations addObject:destinationInstance];
}

- (NSArray *)destinationInstancesForEntityMappingNamed:(NSString *)mappingName sourceInstances:(NSArray *)sourceInstances {
    NSMutableDictionary *associations=[_migrationAssociations objectForKey:mappingName];
    NSMutableArray      *result=[NSMutableArray array];

    for(NSManagedObject *source in sourceInstances) {
        NSArray *destinations=[associations objectForKey:[source objectID]];

        if(destinations != nil)
            [result addObjectsFromArray:destinations];
    }
    return result;
}

- (NSArray *)sourceInstancesForEntityMappingNamed:(NSString *)mappingName destinationInstances:(NSArray *)destinationInstances {
    NSMutableDictionary *associations=[_migrationAssociations objectForKey:mappingName];
    NSMutableArray      *result=[NSMutableArray array];

    for(NSManagedObjectID *sourceID in associations) {
        NSArray *destinations=[associations objectForKey:sourceID];

        for(NSManagedObject *destination in destinationInstances) {
            if([destinations containsObject:destination]) {
                [result addObject:[_sourceContext objectWithID:sourceID]];
                break;
            }
        }
    }
    return result;
}

- (NSArray *)_allDestinationInstancesForMapping:(NSEntityMapping *)mapping {
    NSMutableDictionary *associations=[_migrationAssociations objectForKey:[mapping name]];
    NSMutableArray      *result=[NSMutableArray array];

    for(NSArray *destinations in [associations allValues])
        [result addObjectsFromArray:destinations];

    return result;
}

- (BOOL)_performMigrationFromURL:(NSURL *)sourceURL
                      type:(NSString *)sStoreType
                   options:(NSDictionary *)sOptions
          withMappingModel:(NSMappingModel *)mappings
        toDestinationURL:(NSURL *)dURL
         destinationType:(NSString *)dStoreType
      destinationOptions:(NSDictionary *)dOptions
                     error:(NSError **)error {
    if(mappings == nil)
        mappings=[NSMappingModel inferredMappingModelForSourceModel:_sourceModel destinationModel:_destinationModel error:error];
    if(mappings == nil)
        return NO;

    mappings=[mappings retain];
    [_mappingModel release];
    _mappingModel=mappings;

    NSPersistentStoreCoordinator *sourceCoordinator=[[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:_sourceModel];
    NSPersistentStore *sourceStore=[sourceCoordinator addPersistentStoreWithType:sStoreType configuration:nil URL:sourceURL options:sOptions error:error];

    if(sourceStore == nil)
        return NO;

    NSPersistentStoreCoordinator *destinationCoordinator=[[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:_destinationModel];
    NSPersistentStore *destinationStore=[destinationCoordinator addPersistentStoreWithType:dStoreType configuration:nil URL:dURL options:dOptions error:error];

    if(destinationStore == nil)
        return NO;

    _sourceContext=[[NSManagedObjectContext alloc] init];
    [_sourceContext setPersistentStoreCoordinator:sourceCoordinator];
    _destinationContext=[[NSManagedObjectContext alloc] init];
    [_destinationContext setPersistentStoreCoordinator:destinationCoordinator];

    NSUInteger mappingCount=[[_mappingModel entityMappings] count];
    NSUInteger mappingIndex=0;

    for(NSEntityMapping *mapping in [_mappingModel entityMappings]) {
        _migrationProgress = mappingCount > 0 ? (float)mappingIndex/(float)mappingCount : 0.0f;
        mappingIndex++;
        _currentEntityMapping=mapping;

        NSString *policyName=[mapping entityMigrationPolicyClassName];
        Class policyClass=policyName ? NSClassFromString(policyName) : [NSEntityMigrationPolicy class];

        if(policyClass == Nil)
            policyClass=[NSEntityMigrationPolicy class];

        NSEntityMigrationPolicy *policy=[[policyClass alloc] init];

        if(![policy beginEntityMapping:mapping manager:self error:error]) {
            [policy release];
            return NO;
        }

        if([mapping sourceEntityName] != nil) {
            NSFetchRequest *request=[[NSFetchRequest alloc] init];
            [request setEntity:[self sourceEntityForEntityMapping:mapping]];
            NSArray *sources=[_sourceContext executeFetchRequest:request error:error];
            [request release];

            if(sources == nil) {
                [policy release];
                return NO;
            }

            for(NSManagedObject *source in sources) {
                if(![policy createDestinationInstancesForSourceInstance:source entityMapping:mapping manager:self error:error]) {
                    [policy release];
                    return NO;
                }
            }

            if(![policy endInstanceCreationForEntityMapping:mapping manager:self error:error]) {
                [policy release];
                return NO;
            }

            for(NSManagedObject *destination in [self _allDestinationInstancesForMapping:mapping]) {
                if(![policy createRelationshipsForDestinationInstance:destination entityMapping:mapping manager:self error:error]) {
                    [policy release];
                    return NO;
                }
            }

            if(![policy endRelationshipCreationForEntityMapping:mapping manager:self error:error]) {
                [policy release];
                return NO;
            }

            if(![policy performCustomValidationForEntityMapping:mapping manager:self error:error]) {
                [policy release];
                return NO;
            }
        }

        if(![policy endEntityMapping:mapping manager:self error:error]) {
            [policy release];
            return NO;
        }
        [policy release];
    }

    if(![_destinationContext save:error])
        return NO;

    return YES;
}

- (BOOL)migrateStoreFromURL:(NSURL *)sourceURL
                      type:(NSString *)sStoreType
                   options:(NSDictionary *)sOptions
          withMappingModel:(NSMappingModel *)mappings
        toDestinationURL:(NSURL *)dURL
         destinationType:(NSString *)dStoreType
      destinationOptions:(NSDictionary *)dOptions
                     error:(NSError **)error {
    BOOL result=[self _performMigrationFromURL:sourceURL type:sStoreType options:sOptions withMappingModel:mappings toDestinationURL:dURL destinationType:dStoreType destinationOptions:dOptions error:error];

    [self _teardownMigration];
    return result;
}

- (void)_teardownMigration {
    [_sourceContext release];
    _sourceContext=nil;
    [_destinationContext release];
    _destinationContext=nil;
    [_mappingModel release];
    _mappingModel=nil;
    _currentEntityMapping=nil;
    _migrationProgress=0.0f;
    [_migrationAssociations removeAllObjects];
}

@end
