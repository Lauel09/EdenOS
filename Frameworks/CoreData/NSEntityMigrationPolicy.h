/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreData/CoreDataExports.h>

@class NSEntityMapping, NSMigrationManager, NSManagedObject;

COREDATA_EXPORT NSString * const NSMigrationDestinationObjectKey;
COREDATA_EXPORT NSString * const NSMigrationEntityMappingKey;
COREDATA_EXPORT NSString * const NSMigrationEntityPolicyKey;
COREDATA_EXPORT NSString * const NSMigrationManagerKey;
COREDATA_EXPORT NSString * const NSMigrationPropertyMappingKey;
COREDATA_EXPORT NSString * const NSMigrationSourceObjectKey;

@interface NSEntityMigrationPolicy : NSObject

- (BOOL)beginEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;
- (BOOL)createDestinationInstancesForSourceInstance:(NSManagedObject *)sInstance entityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;
- (BOOL)endInstanceCreationForEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;
- (BOOL)createRelationshipsForDestinationInstance:(NSManagedObject *)dInstance entityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;
- (BOOL)endRelationshipCreationForEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;
- (BOOL)performCustomValidationForEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;
- (BOOL)endEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error;

@end
