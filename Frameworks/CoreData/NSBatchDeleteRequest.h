/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>
#import <CoreData/NSPersistentStoreRequest.h>
#import <CoreData/NSPersistentStoreResult.h>

@class NSFetchRequest, NSManagedObjectID;

@interface NSBatchDeleteRequest : NSPersistentStoreRequest {
    NSBatchDeleteRequestResultType _resultType;
    NSFetchRequest *_fetchRequest;
    NSArray *_objectIDs;
}

- (instancetype)initWithFetchRequest:(NSFetchRequest *)fetch;
- (instancetype)initWithObjectIDs:(NSArray *)objects;

- (NSBatchDeleteRequestResultType)resultType;
- (NSFetchRequest *)fetchRequest;

- (void)setResultType:(NSBatchDeleteRequestResultType)value;

- (NSArray *)_objectIDs;

@end
