/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSArray.h>

@class NSPersistentStore;

typedef enum {
    NSFetchRequestType = 1,
    NSSaveRequestType = 2,
    NSBatchInsertRequestType = 5,
    NSBatchUpdateRequestType = 6,
    NSBatchDeleteRequestType = 7
} NSPersistentStoreRequestType;

@interface NSPersistentStoreRequest : NSObject <NSCopying> {
    NSArray *_affectedStores;
}

- (NSArray *)affectedStores;
- (void)setAffectedStores:(NSArray *)value;
- (NSPersistentStoreRequestType)requestType;

@end
