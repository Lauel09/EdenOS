/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSEntityMigrationPolicy.h>
#import <CoreData/NSEntityMapping.h>
#import <CoreData/NSMigrationManager.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSRelationshipDescription.h>
#import <CoreData/NSPropertyDescription.h>

@implementation NSEntityMigrationPolicy

- (BOOL)beginEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    return YES;
}

- (BOOL)createDestinationInstancesForSourceInstance:(NSManagedObject *)sInstance entityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    NSManagedObjectContext *destinationContext = [manager destinationContext];
    NSEntityDescription    *destinationEntity = [manager destinationEntityForEntityMapping:mapping];
    NSManagedObject        *dInstance = [NSEntityDescription insertNewObjectForEntityForName:[destinationEntity name]
                                                                     inManagedObjectContext:destinationContext];

    NSDictionary *sourceProperties = [[sInstance entity] propertiesByName];

    for(NSPropertyDescription *property in [destinationEntity properties]) {
        NSString *name = [property name];

        if([property isKindOfClass:[NSRelationshipDescription class]])
            continue;

        id value = [sourceProperties objectForKey:name] ? [sInstance valueForKey:name] : nil;

        if(value == nil && [property isKindOfClass:[NSAttributeDescription class]])
            value = [(NSAttributeDescription *)property defaultValue];
        if(value != nil)
            [dInstance setValue:value forKey:name];
    }

    [manager associateSourceInstance:sInstance withDestinationInstance:dInstance forEntityMapping:mapping];

    return YES;
}

- (BOOL)endInstanceCreationForEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    return YES;
}

- (BOOL)createRelationshipsForDestinationInstance:(NSManagedObject *)dInstance entityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    NSEntityDescription *destinationEntity = [manager destinationEntityForEntityMapping:mapping];
    NSArray             *sourceInstances = [manager sourceInstancesForEntityMappingNamed:[mapping name]
                                                                   destinationInstances:[NSArray arrayWithObject:dInstance]];
    NSManagedObject     *sInstance = [sourceInstances count] ? [sourceInstances objectAtIndex:0] : nil;

    if(sInstance == nil)
        return YES;

    for(NSRelationshipDescription *relationship in [[destinationEntity relationshipsByName] allValues]) {
        NSString *name = [relationship name];
        id value = [sInstance valueForKey:name];

        if(value == nil)
            continue;

        if([relationship isToMany]) {
            NSMutableSet *mapped = [NSMutableSet set];

            for(NSManagedObject *related in value) {
                NSArray *destinations = [manager destinationInstancesForEntityMappingNamed:[mapping name]
                                                                           sourceInstances:[NSArray arrayWithObject:related]];
                [mapped addObjectsFromArray:destinations];
            }
            [dInstance setValue:mapped forKey:name];
        }
        else {
            NSArray *destinations = [manager destinationInstancesForEntityMappingNamed:[mapping name]
                                                                       sourceInstances:[NSArray arrayWithObject:value]];

            if([destinations count])
                [dInstance setValue:[destinations objectAtIndex:0] forKey:name];
        }
    }

    return YES;
}

- (BOOL)endRelationshipCreationForEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    return YES;
}

- (BOOL)performCustomValidationForEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    return YES;
}

- (BOOL)endEntityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    return YES;
}

@end
