// SPDX-License-Identifier: MPL-2.0
#import <Foundation/NSObject.h>
#include <stdint.h>

@class NSManagedObjectID, NSPropertyDescription, NSDictionary;

@interface NSIncrementalStoreNode : NSObject {
    NSManagedObjectID *_objectID;
    NSDictionary *_values;
    uint64_t _version;
}

- (instancetype)initWithObjectID:(NSManagedObjectID *)objectID withValues:(NSDictionary *)values version:(uint64_t)version;

- (void)updateWithValues:(NSDictionary *)values version:(uint64_t)version;

@property (nonatomic, readonly, strong) NSManagedObjectID *objectID;

@property (nonatomic, readonly) uint64_t version;

- (nullable id)valueForPropertyDescription:(NSPropertyDescription *)prop;

@end
