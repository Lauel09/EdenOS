/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSMappingModel.h>
#import <CoreData/NSEntityMapping.h>
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSManagedObjectModel.h>

@implementation NSMappingModel

+ (NSMappingModel *)mappingModelFromBundles:(NSArray *)bundles forSourceModel:(NSManagedObjectModel *)sourceModel destinationModel:(NSManagedObjectModel *)destinationModel {
    return [self inferredMappingModelForSourceModel:sourceModel destinationModel:destinationModel error:NULL];
}

+ (NSMappingModel *)inferredMappingModelForSourceModel:(NSManagedObjectModel *)sourceModel destinationModel:(NSManagedObjectModel *)destinationModel error:(NSError **)error {
    NSMappingModel    *result = [[[NSMappingModel alloc] init] autorelease];
    NSMutableArray    *mappings = [NSMutableArray array];
    NSDictionary      *sourceEntities = [sourceModel entitiesByName];
    NSDictionary      *destinationEntities = [destinationModel entitiesByName];
    NSMutableSet      *names = [NSMutableSet setWithArray:[sourceEntities allKeys]];

    [names addObjectsFromArray:[destinationEntities allKeys]];

    for(NSString *name in names) {
        NSEntityDescription *source = [sourceEntities objectForKey:name];
        NSEntityDescription *destination = [destinationEntities objectForKey:name];
        NSEntityMapping *mapping = [[NSEntityMapping alloc] init];

        [mapping setName:[NSString stringWithFormat:@"IEM_%@_%@", source && destination ? @"Transform" : (destination ? @"Add" : @"Remove"), name]];
        [mapping setSourceEntityName:source ? name : nil];
        [mapping setDestinationEntityName:destination ? name : nil];

        if(source && destination) {
            [mapping setMappingType:NSTransformEntityMappingType];
            [mapping setSourceEntityVersionHash:[source versionHash]];
            [mapping setDestinationEntityVersionHash:[destination versionHash]];
        }
        else if(destination)
            [mapping setMappingType:NSAddEntityMappingType];
        else
            [mapping setMappingType:NSRemoveEntityMappingType];

        [mappings addObject:mapping];
        [mapping release];
    }

    [result setEntityMappings:mappings];

    return result;
}

-initWithContentsOfURL:(NSURL *)url {
    return nil;
}

- (void)dealloc {
    [_entityMappings release];
    [super dealloc];
}

- (NSArray *)entityMappings { return _entityMappings; }

- (NSEntityMapping *)entityMappingForName:(NSString *)name {
    for(NSEntityMapping *check in _entityMappings)
        if([[check name] isEqual:name])
            return check;
    return nil;
}

- (NSDictionary *)entityMappingsByName {
    NSMutableDictionary *result = [NSMutableDictionary dictionary];

    for(NSEntityMapping *check in _entityMappings)
        [result setObject:check forKey:[check name]];

    return result;
}

- (void)setEntityMappings:(NSArray *)value {
    value = [value copy];
    [_entityMappings release];
    _entityMappings = value;
}

@end
