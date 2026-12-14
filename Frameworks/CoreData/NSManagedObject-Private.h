#import <CoreData/NSManagedObject.h>

@interface NSManagedObject (private)
- initWithObjectID:(NSManagedObjectID *)objectID managedObjectContext:(NSManagedObjectContext *)context;
- (void)_rollbackChanges;
- (void)_setDeleted:(BOOL)value;
- (NSDictionary *)_staleSnapshotIfMaterialized;
- (void)_restoreStaleSnapshot:(NSDictionary *)snapshot;
- (void)_reloadCommittedValues;
@end
