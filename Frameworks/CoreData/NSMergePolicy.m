/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSMergePolicy.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObjectID.h>
#import <CoreData/CoreDataErrors.h>

@implementation NSMergeConflict

-initWithSource:(NSManagedObject *)sourceObject newVersion:(NSUInteger)newVersion oldVersion:(NSUInteger)oldVersion cachedSnapshot:(NSDictionary *)cachedSnapshot persistedSnapshot:(NSDictionary *)persistedSnapshot {
    _sourceObject = sourceObject;
    _newVersion = newVersion;
    _oldVersion = oldVersion;
    _cachedSnapshot = [cachedSnapshot copy];
    _persistedSnapshot = [persistedSnapshot copy];
    return self;
}

-(void)dealloc {
    [_cachedSnapshot release];
    [_persistedSnapshot release];
    [super dealloc];
}

-(NSUInteger)newVersionNumber { return _newVersion; }
-(NSUInteger)oldVersionNumber { return _oldVersion; }
-(NSDictionary *)cachedSnapshot { return _cachedSnapshot; }
-(NSDictionary *)persistedSnapshot { return _persistedSnapshot; }
-(NSManagedObject *)sourceObject { return _sourceObject; }
-(NSManagedObject *)object { return _sourceObject; }
-(NSManagedObjectID *)objectID { return [_sourceObject objectID]; }

@end

static NSMergePolicy *gErrorPolicy = nil;
static NSMergePolicy *gRollbackPolicy = nil;
static NSMergePolicy *gOverwritePolicy = nil;
static NSMergePolicy *gObjectTrumpPolicy = nil;
static NSMergePolicy *gStoreTrumpPolicy = nil;

@implementation NSMergePolicy

+ (void)initialize {
    if(self == [NSMergePolicy class]) {
        NSErrorMergePolicy = [[self errorMergePolicy] retain];
        NSRollbackMergePolicy = [[self rollbackMergePolicy] retain];
        NSOverwriteMergePolicy = [[self overwriteMergePolicy] retain];
        NSMergeByPropertyObjectTrumpMergePolicy = [[self mergeByPropertyObjectTrumpMergePolicy] retain];
        NSMergeByPropertyStoreTrumpMergePolicy = [[self mergeByPropertyStoreTrumpMergePolicy] retain];
    }
}

+ (NSMergePolicy *)errorMergePolicy {
    if(gErrorPolicy == nil) gErrorPolicy = [[NSMergePolicy alloc] initWithMergeType:NSErrorMergePolicyType];
    return gErrorPolicy;
}

+ (NSMergePolicy *)rollbackMergePolicy {
    if(gRollbackPolicy == nil) gRollbackPolicy = [[NSMergePolicy alloc] initWithMergeType:NSRollbackMergePolicyType];
    return gRollbackPolicy;
}

+ (NSMergePolicy *)overwriteMergePolicy {
    if(gOverwritePolicy == nil) gOverwritePolicy = [[NSMergePolicy alloc] initWithMergeType:NSOverwriteMergePolicyType];
    return gOverwritePolicy;
}

+ (NSMergePolicy *)mergeByPropertyObjectTrumpMergePolicy {
    if(gObjectTrumpPolicy == nil) gObjectTrumpPolicy = [[NSMergePolicy alloc] initWithMergeType:NSMergeByPropertyObjectTrumpMergePolicyType];
    return gObjectTrumpPolicy;
}

+ (NSMergePolicy *)mergeByPropertyStoreTrumpMergePolicy {
    if(gStoreTrumpPolicy == nil) gStoreTrumpPolicy = [[NSMergePolicy alloc] initWithMergeType:NSMergeByPropertyStoreTrumpMergePolicyType];
    return gStoreTrumpPolicy;
}

- (id)initWithMergeType:(NSMergePolicyType)type {
    _mergeType = type;
    return self;
}

- (NSMergePolicyType)mergeType {
    return _mergeType;
}

- (BOOL)resolveOptimisticLockingVersionConflicts:(NSArray *)list error:(NSError **)error {
    NSMutableArray *conflicts = [NSMutableArray array];
    BOOL ok = YES;

    for(NSMergeConflict *conflict in list) {
        NSManagedObject *object = [conflict sourceObject];
        NSDictionary *persisted = [conflict persistedSnapshot];

        if(_mergeType == NSRollbackMergePolicyType) {
            [[object managedObjectContext] rollback];
            continue;
        }

        if(_mergeType == NSErrorMergePolicyType) {
            ok = NO;
            [conflicts addObject:conflict];
            continue;
        }

        NSDictionary *changed = [object changedValues];

        for(NSString *key in persisted) {
            id storeValue = [persisted objectForKey:key];

            if(_mergeType == NSMergeByPropertyObjectTrumpMergePolicyType && [changed objectForKey:key] != nil)
                continue;
            if(_mergeType == NSOverwriteMergePolicyType)
                continue;

            [object setPrimitiveValue:storeValue forKey:key];
        }
    }

    if(!ok && error != NULL) {
        NSDictionary *userInfo = [NSDictionary dictionaryWithObjectsAndKeys:
            [NSArray arrayWithArray:conflicts], NSPersistentStoreSaveConflictsErrorKey,
            @"Unable to merge the changes", NSLocalizedDescriptionKey, nil];
        *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSManagedObjectMergeError userInfo:userInfo];
    }

    return ok;
}

- (BOOL)resolveConstraintConflicts:(NSArray *)list error:(NSError **)error {
    return YES;
}

- (BOOL)resolveConflicts:(NSArray *)list error:(NSError **)error {
    return [self resolveOptimisticLockingVersionConflicts:list error:error];
}

@end
