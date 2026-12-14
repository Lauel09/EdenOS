/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/Foundation.h>

@class NSFetchRequest, NSManagedObjectContext, NSIndexPath, NSFetchedResultsController;

@protocol NSFetchedResultsSectionInfo
- (NSString *)name;
- (NSString *)indexTitle;
- (NSUInteger)numberOfObjects;
- (NSArray *)objects;
@end

@interface NSFetchedResultsController : NSObject {
    NSFetchRequest *_fetchRequest;
    NSManagedObjectContext *_managedObjectContext;
    NSString *_sectionNameKeyPath;
    NSString *_cacheName;
    NSArray *_fetchedObjects;
    NSArray *_sections;
    id _delegate;
}

- (instancetype)initWithFetchRequest:(NSFetchRequest *)fetchRequest
                managedObjectContext:(NSManagedObjectContext *)context
                  sectionNameKeyPath:(NSString *)sectionNameKeyPath
                           cacheName:(NSString *)name;

- (BOOL)performFetch:(NSError **)error;

- (NSFetchRequest *)fetchRequest;
- (NSManagedObjectContext *)managedObjectContext;
- (NSString *)sectionNameKeyPath;
- (NSString *)cacheName;

- (NSArray *)fetchedObjects;

- (id)objectAtIndexPath:(NSIndexPath *)indexPath;
- (NSIndexPath *)indexPathForObject:(id)object;

- (NSArray *)sections;
- (NSArray *)sectionIndexTitles;
- (NSString *)sectionIndexTitleForSectionName:(NSString *)sectionName;

- (id)delegate;
- (void)setDelegate:(id)value;

+ (void)deleteCacheWithName:(NSString *)name;

@end
