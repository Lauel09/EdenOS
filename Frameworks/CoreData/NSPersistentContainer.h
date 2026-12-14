/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSManagedObjectModel, NSManagedObjectContext, NSPersistentStoreDescription, NSPersistentStoreCoordinator, NSError;

@interface NSPersistentContainer : NSObject {
    NSString *_name;
    NSManagedObjectModel *_managedObjectModel;
    NSManagedObjectContext *_viewContext;
    NSArray *_persistentStoreDescriptions;
}

+ (instancetype)persistentContainerWithName:(NSString *)name;
+ (instancetype)persistentContainerWithName:(NSString *)name managedObjectModel:(NSManagedObjectModel *)model;

+ (NSURL *)defaultDirectoryURL;

- (instancetype)initWithName:(NSString *)name;
- (instancetype)initWithName:(NSString *)name managedObjectModel:(NSManagedObjectModel *)model;

- (NSString *)name;
- (NSManagedObjectContext *)viewContext;
- (NSManagedObjectModel *)managedObjectModel;
- (NSPersistentStoreCoordinator *)persistentStoreCoordinator;
- (NSArray *)persistentStoreDescriptions;

- (void)setPersistentStoreDescriptions:(NSArray *)value;

- (void)loadPersistentStoresWithCompletionHandler:(void (^)(NSPersistentStoreDescription *description, NSError *error))block;

- (NSManagedObjectContext *)newBackgroundContext;
- (void)performBackgroundTask:(void (^)(NSManagedObjectContext *context))block;

@end
