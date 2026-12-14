/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSPersistentStoreResult.h>
#import <CoreData/NSBatchInsertRequest.h>
#import <CoreData/NSBatchUpdateRequest.h>
#import <CoreData/NSBatchDeleteRequest.h>

@interface NSBatchInsertRequest (F33Private)
- (NSEntityDescription *)_resolvedEntity;
- (void)_setResolvedEntity:(NSEntityDescription *)entity;
@end

@interface NSBatchUpdateRequest (F33Private)
- (NSEntityDescription *)_resolvedEntity;
- (void)_setResolvedEntity:(NSEntityDescription *)entity;
@end

@interface NSBatchInsertResult (private)
- (id)_initWithResult:(id)result resultType:(NSBatchInsertRequestResultType)type;
@end

@interface NSBatchUpdateResult (private)
- (id)_initWithResult:(id)result resultType:(NSBatchUpdateRequestResultType)type;
@end

@interface NSBatchDeleteResult (private)
- (id)_initWithResult:(id)result resultType:(NSBatchDeleteRequestResultType)type;
@end
