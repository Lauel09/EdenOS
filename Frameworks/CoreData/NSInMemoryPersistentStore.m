#import "NSInMemoryPersistentStore.h"
#import "NSPersistentHistory-Private.h"
#import <CoreData/NSPersistentStoreCoordinator.h>
#import <CoreData/NSAtomicStoreCacheNode.h>
#import <CoreData/NSPropertyDescription.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSEntityDescription.h>

@implementation NSInMemoryPersistentStore

+(NSDictionary *)metadataForPersistentStoreWithURL:(NSURL *)url error:(NSError **)error {
   return nil;
}

-(NSString *)type {
   return NSInMemoryStoreType;
}

-(BOOL)load:(NSError **)errorp {
   return YES;
}

-(BOOL)save:(NSError **)error {
   return YES;
}

- (BOOL)_historyTrackingEnabled {
   return NO;
}

-(id)newReferenceObjectForManagedObject:(NSManagedObject *)managedObject {
   return [NSNumber numberWithInteger:++_nextReferenceObject];
}

-(void)updateCacheNode:(NSAtomicStoreCacheNode *)node fromManagedObject:(NSManagedObject *)managedObject {
   if(node==nil)
    return;

   for(NSPropertyDescription *property in [[managedObject entity] properties]){
    NSString *name=[property name];

    [node setValue:[managedObject primitiveValueForKey:name] forKey:name];
   }
}

@end
