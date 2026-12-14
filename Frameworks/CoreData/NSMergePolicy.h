/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSManagedObject, NSManagedObjectID, NSMergeConflict;

typedef enum {
    NSErrorMergePolicyType = 0x00,
    NSMergeByPropertyObjectTrumpMergePolicyType = 0x01,
    NSMergeByPropertyStoreTrumpMergePolicyType = 0x02,
    NSOverwriteMergePolicyType = 0x03,
    NSRollbackMergePolicyType = 0x04
} NSMergePolicyType;

@interface NSMergeConflict : NSObject {
    NSUInteger _newVersion;
    NSUInteger _oldVersion;
    NSDictionary *_cachedSnapshot;
    NSDictionary *_persistedSnapshot;
    NSManagedObject *_sourceObject;
}

- initWithSource:(NSManagedObject *)sourceObject newVersion:(NSUInteger)newVersion oldVersion:(NSUInteger)oldVersion cachedSnapshot:(NSDictionary *)cachedSnapshot persistedSnapshot:(NSDictionary *)persistedSnapshot;

- (NSUInteger)newVersionNumber;
- (NSUInteger)oldVersionNumber;
- (NSDictionary *)cachedSnapshot;
- (NSDictionary *)persistedSnapshot;
- (NSManagedObject *)sourceObject;
- (NSManagedObject *)object;
- (NSManagedObjectID *)objectID;

@end

@interface NSMergePolicy : NSObject {
    NSMergePolicyType _mergeType;
}

+ (NSMergePolicy *)errorMergePolicy;
+ (NSMergePolicy *)rollbackMergePolicy;
+ (NSMergePolicy *)overwriteMergePolicy;
+ (NSMergePolicy *)mergeByPropertyObjectTrumpMergePolicy;
+ (NSMergePolicy *)mergeByPropertyStoreTrumpMergePolicy;

@property (readonly) NSMergePolicyType mergeType;

- (id)initWithMergeType:(NSMergePolicyType)type;

- (BOOL)resolveConflicts:(NSArray *)list error:(NSError **)error;
- (BOOL)resolveOptimisticLockingVersionConflicts:(NSArray *)list error:(NSError **)error;
- (BOOL)resolveConstraintConflicts:(NSArray *)list error:(NSError **)error;

@end
