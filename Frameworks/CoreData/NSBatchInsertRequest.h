/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreData/NSPersistentStoreRequest.h>
#import <CoreData/NSPersistentStoreResult.h>

@class NSEntityDescription, NSManagedObject, NSMutableDictionary;

@interface NSBatchInsertRequest : NSPersistentStoreRequest {
    NSBatchInsertRequestResultType _resultType;
    NSEntityDescription *_entity;
    NSString *_entityName;
    NSArray *_objects;
    id _handler;
    BOOL _handlerIsManagedObject;
}

- (instancetype)initWithEntityName:(NSString *)entityName objects:(NSArray *)dictionaries;
- (instancetype)initWithEntity:(NSEntityDescription *)entity objects:(NSArray *)dictionaries;
- (instancetype)initWithEntity:(NSEntityDescription *)entity dictionaryHandler:(BOOL (^)(NSMutableDictionary *obj))handler;
- (instancetype)initWithEntity:(NSEntityDescription *)entity managedObjectHandler:(BOOL (^)(NSManagedObject *obj))handler;

- (NSBatchInsertRequestResultType)resultType;
- (NSString *)entityName;
- (NSEntityDescription *)entity;
- (NSArray *)objects;

- (void)setResultType:(NSBatchInsertRequestResultType)value;
- (void)setEntityName:(NSString *)value;
- (void)setEntity:(NSEntityDescription *)value;
- (void)setObjects:(NSArray *)value;

@end
