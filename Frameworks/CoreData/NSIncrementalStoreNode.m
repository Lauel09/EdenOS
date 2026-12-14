// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSIncrementalStoreNode.h>
#import <CoreData/NSManagedObjectID.h>
#import <CoreData/NSPropertyDescription.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSString.h>

@implementation NSIncrementalStoreNode

- initWithObjectID:(NSManagedObjectID *)objectID withValues:(NSDictionary *)values version:(uint64_t)version {
    self=[super init];
    if(self){
        _objectID=[objectID retain];
        _values=[values copy];
        _version=version;
    }
    return self;
}

- (void)updateWithValues:(NSDictionary *)values version:(uint64_t)version {
    values=[values copy];
    [_values release];
    _values=values;
    _version=version;
}

- (void)dealloc {
    [_objectID release];
    [_values release];
    [super dealloc];
}

- (NSManagedObjectID *)objectID {
    return _objectID;
}

- (uint64_t)version {
    return _version;
}

- (id)valueForPropertyDescription:(NSPropertyDescription *)prop {
    return [_values objectForKey:[prop name]];
}

@end
