// SPDX-License-Identifier: MPL-2.0
#import <CoreData/NSPersistentStoreResult.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSManagedObjectContext.h>

@interface NSAsynchronousFetchResult (F33Delivery)
+ (void)_f33StartFetchWithResult:(NSAsynchronousFetchResult *)result request:(NSAsynchronousFetchRequest *)request context:(NSManagedObjectContext *)context;
@end
