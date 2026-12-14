/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSSet.h>

@class NSPersistentHistoryTransaction, NSManagedObjectID, NSPropertyDescription, NSEntityDescription, NSFetchRequest, NSManagedObjectContext;

typedef enum {
    NSPersistentHistoryChangeTypeInsert = 0,
    NSPersistentHistoryChangeTypeUpdate = 1,
    NSPersistentHistoryChangeTypeDelete = 2
} NSPersistentHistoryChangeType;

@interface NSPersistentHistoryChange : NSObject <NSCopying> {
    int64_t _changeID;
    NSManagedObjectID *_changedObjectID;
    NSPersistentHistoryChangeType _changeType;
    NSDictionary *_tombstone;
    NSPersistentHistoryTransaction *_transaction;
    NSSet *_updatedProperties;
}
+ (NSEntityDescription *)entityDescriptionWithContext:(NSManagedObjectContext *)context;
+ (NSEntityDescription *)entityDescription;
+ (NSFetchRequest *)fetchRequest;
- (int64_t)changeID;
- (NSManagedObjectID *)changedObjectID;
- (NSPersistentHistoryChangeType)changeType;
- (NSDictionary *)tombstone;
- (NSPersistentHistoryTransaction *)transaction;
- (NSSet *)updatedProperties;
@end
