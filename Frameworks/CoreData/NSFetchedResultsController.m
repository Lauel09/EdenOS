/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSFetchedResultsController.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSManagedObjectContext.h>
#import <Foundation/NSIndexPath.h>
#import <Foundation/NSRaise.h>

@interface _NSFetchedResultsSectionInfo : NSObject <NSFetchedResultsSectionInfo> {
    NSString *_name;
    NSArray *_objects;
}
- initWithName:(NSString *)name objects:(NSArray *)objects;
@end

@implementation _NSFetchedResultsSectionInfo
- initWithName:(NSString *)name objects:(NSArray *)objects {
    _name = [name copy];
    _objects = [objects retain];
    return self;
}
- (void)dealloc {
    [_name release];
    [_objects release];
    [super dealloc];
}
- (NSString *)name { return _name; }
- (NSString *)indexTitle {
    if([_name length] == 0)
        return nil;
    return [[_name substringToIndex:1] uppercaseString];
}
- (NSUInteger)numberOfObjects { return [_objects count]; }
- (NSArray *)objects { return _objects; }
@end

@implementation NSFetchedResultsController

- (instancetype)initWithFetchRequest:(NSFetchRequest *)fetchRequest
                managedObjectContext:(NSManagedObjectContext *)context
                  sectionNameKeyPath:(NSString *)sectionNameKeyPath
                           cacheName:(NSString *)name {
    _fetchRequest = [fetchRequest retain];
    _managedObjectContext = [context retain];
    _sectionNameKeyPath = [sectionNameKeyPath copy];
    _cacheName = [name copy];
    return self;
}

- (void)dealloc {
    [_fetchRequest release];
    [_managedObjectContext release];
    [_sectionNameKeyPath release];
    [_cacheName release];
    [_fetchedObjects release];
    [_sections release];
    [super dealloc];
}

- (BOOL)performFetch:(NSError **)error {
    NSArray *objects = [_managedObjectContext executeFetchRequest:_fetchRequest error:error];

    if(objects == nil)
        return NO;

    objects = [[objects copy] autorelease];

    NSMutableArray *sections = [NSMutableArray array];

    if(_sectionNameKeyPath == nil) {
        [sections addObject:[[[_NSFetchedResultsSectionInfo alloc] initWithName:nil objects:objects] autorelease]];
    }
    else {
        NSString *currentName = nil;
        NSMutableArray *currentObjects = nil;

        for(id object in objects) {
            NSString *name = [object valueForKeyPath:_sectionNameKeyPath];

            if(currentObjects == nil || ![name isEqual:currentName]) {
                if(currentObjects != nil)
                    [sections addObject:[[[_NSFetchedResultsSectionInfo alloc] initWithName:currentName objects:currentObjects] autorelease]];
                currentName = name;
                currentObjects = [NSMutableArray array];
            }
            [currentObjects addObject:object];
        }
        if(currentObjects != nil)
            [sections addObject:[[[_NSFetchedResultsSectionInfo alloc] initWithName:currentName objects:currentObjects] autorelease]];
    }

    [_fetchedObjects release];
    _fetchedObjects = [objects retain];
    [_sections release];
    _sections = [sections copy];

    return YES;
}

- (NSFetchRequest *)fetchRequest { return _fetchRequest; }
- (NSManagedObjectContext *)managedObjectContext { return _managedObjectContext; }
- (NSString *)sectionNameKeyPath { return _sectionNameKeyPath; }
- (NSString *)cacheName { return _cacheName; }
- (NSArray *)fetchedObjects { return _fetchedObjects; }
- (NSArray *)sections { return _sections; }
- (id)delegate { return _delegate; }
- (void)setDelegate:(id)value { _delegate = value; }

- (id)objectAtIndexPath:(NSIndexPath *)indexPath {
    if(indexPath == nil || [indexPath length] < 2)
        return nil;
    NSUInteger section = [indexPath indexAtPosition:0];
    NSUInteger row = [indexPath indexAtPosition:1];

    if(section >= [_sections count])
        return nil;
    id <NSFetchedResultsSectionInfo> info = [_sections objectAtIndex:section];
    if(row >= [[info objects] count])
        return nil;
    return [[info objects] objectAtIndex:row];
}

- (NSIndexPath *)indexPathForObject:(id)object {
    NSUInteger index = 0;

    for(id <NSFetchedResultsSectionInfo> info in _sections) {
        NSUInteger row = [[info objects] indexOfObjectIdenticalTo:object];

        if(row != NSNotFound) {
            NSUInteger indexes[2] = { index, row };
            return [NSIndexPath indexPathWithIndexes:indexes length:2];
        }
        index++;
    }
    return nil;
}

- (NSString *)sectionIndexTitleForSectionName:(NSString *)sectionName {
    if([sectionName length] == 0)
        return nil;
    return [[sectionName substringToIndex:1] uppercaseString];
}

- (NSArray *)sectionIndexTitles {
    NSMutableArray *titles = [NSMutableArray array];

    for(id <NSFetchedResultsSectionInfo> info in _sections) {
        NSString *title = [info indexTitle];

        if(title != nil && ![titles containsObject:title])
            [titles addObject:title];
    }
    return titles;
}

+ (void)deleteCacheWithName:(NSString *)name {
}

@end
