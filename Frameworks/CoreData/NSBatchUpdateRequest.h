/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreData/NSPersistentStoreRequest.h>
#import <CoreData/NSPersistentStoreResult.h>

@class NSEntityDescription, NSPredicate, NSDictionary;

@interface NSBatchUpdateRequest : NSPersistentStoreRequest {
    NSBatchUpdateRequestResultType _resultType;
    NSEntityDescription *_entity;
    NSString *_entityName;
    NSPredicate *_predicate;
    BOOL _includesSubentities;
    NSDictionary *_propertiesToUpdate;
}

+ (instancetype)batchUpdateRequestWithEntityName:(NSString *)entityName;

- (instancetype)initWithEntityName:(NSString *)entityName;
- (instancetype)initWithEntity:(NSEntityDescription *)entity;

- (NSString *)entityName;
- (NSEntityDescription *)entity;
- (NSPredicate *)predicate;
- (BOOL)includesSubentities;
- (NSBatchUpdateRequestResultType)resultType;
- (NSDictionary *)propertiesToUpdate;

- (void)setPredicate:(NSPredicate *)value;
- (void)setIncludesSubentities:(BOOL)value;
- (void)setResultType:(NSBatchUpdateRequestResultType)value;
- (void)setPropertiesToUpdate:(NSDictionary *)value;

@end
