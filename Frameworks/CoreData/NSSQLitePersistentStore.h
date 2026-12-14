/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSAtomicStore.h>

@interface NSSQLitePersistentStore : NSAtomicStore {
    void *_database;
    NSMutableSet *_dirtyObjectIDs;
    NSMutableSet *_deletedObjectIDs;
}

@end
