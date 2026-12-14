/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSFetchedResultsController.h>
#import <CoreData/NSFetchRequest.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObjectID.h>
#import <Foundation/NSIndexPath.h>
#import <Foundation/NSRaise.h>

@interface _NSFetchedResultsSectionInfo : NSObject <NSFetchedResultsSectionInfo> {
    NSString *_name;
    NSArray *_objects;
    NSString *_indexTitle;
}
- initWithName:(NSString *)name objects:(NSArray *)objects;
- (void)setIndexTitle:(NSString *)title;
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
    [_indexTitle release];
    [super dealloc];
}
- (NSString *)name { return _name; }
- (NSString *)indexTitle {
    if(_indexTitle != nil)
        return _indexTitle;
    if([_name length] == 0)
        return nil;
    return [[_name substringToIndex:1] uppercaseString];
}
- (void)setIndexTitle:(NSString *)title {
    title = [title copy];
    [_indexTitle release];
    _indexTitle = title;
}
- (NSUInteger)numberOfObjects { return [_objects count]; }
- (NSArray *)objects { return _objects; }
@end

static NSString *FRCCachePath(NSString *name) {
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES);
    NSString *base = [paths count] ? [paths objectAtIndex:0] : NSTemporaryDirectory();

    return [base stringByAppendingPathComponent:[NSString stringWithFormat:@"CoreDataFRC-%@.cache", name]];
}

@implementation NSFetchedResultsController

- (instancetype)initWithFetchRequest:(NSFetchRequest *)fetchRequest
                managedObjectContext:(NSManagedObjectContext *)context
                  sectionNameKeyPath:(NSString *)sectionNameKeyPath
                           cacheName:(NSString *)name {
    _fetchRequest = [fetchRequest retain];
    _managedObjectContext = [context retain];
    _sectionNameKeyPath = [sectionNameKeyPath copy];
    _cacheName = [name copy];
    if(context != nil)
        [[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(_contextDidSave:) name:NSManagedObjectContextDidSaveNotification object:context];
    return self;
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [_fetchRequest release];
    [_managedObjectContext release];
    [_sectionNameKeyPath release];
    [_cacheName release];
    [_fetchedObjects release];
    [_sections release];
    [super dealloc];
}

- (NSArray *)_sectionNamesForObjects:(NSArray *)objects {
    if(_sectionNameKeyPath == nil)
        return nil;

    NSMutableArray *names = [NSMutableArray array];

    for(id object in objects)
        [names addObject:[object valueForKeyPath:_sectionNameKeyPath]];
    return names;
}

- (NSArray *)_sectionsForObjects:(NSArray *)objects sectionNames:(NSArray *)names {
    NSMutableArray *sections = [NSMutableArray array];

    if(_sectionNameKeyPath == nil) {
        [sections addObject:[[[_NSFetchedResultsSectionInfo alloc] initWithName:nil objects:objects] autorelease]];
        return sections;
    }

    NSString *currentName = nil;
    NSMutableArray *currentObjects = nil;

    for(NSUInteger i = 0; i < [objects count]; i++) {
        NSString *name = [names objectAtIndex:i];

        if(currentObjects == nil || ![name isEqual:currentName]) {
            if(currentObjects != nil)
                [sections addObject:[[[_NSFetchedResultsSectionInfo alloc] initWithName:currentName objects:currentObjects] autorelease]];
            currentName = name;
            currentObjects = [NSMutableArray array];
        }
        [currentObjects addObject:[objects objectAtIndex:i]];
    }
    if(currentObjects != nil)
        [sections addObject:[[[_NSFetchedResultsSectionInfo alloc] initWithName:currentName objects:currentObjects] autorelease]];

    return sections;
}

- (NSArray *)_cachedSectionNamesForURIs:(NSArray *)uris {
    if(_cacheName == nil)
        return nil;

    NSDictionary *cache = [NSDictionary dictionaryWithContentsOfFile:FRCCachePath(_cacheName)];

    if(cache == nil || ![[cache objectForKey:@"uris"] isEqual:uris])
        return nil;
    return [cache objectForKey:@"sections"];
}

- (void)_writeCacheWithURIs:(NSArray *)uris sectionNames:(NSArray *)names {
    if(_cacheName == nil || names == nil)
        return;

    NSDictionary *cache = [NSDictionary dictionaryWithObjectsAndKeys:uris, @"uris", names, @"sections", nil];

    [cache writeToFile:FRCCachePath(_cacheName) atomically:YES];
}

- (BOOL)performFetch:(NSError **)error {
    NSArray *objects = [_managedObjectContext executeFetchRequest:_fetchRequest error:error];

    if(objects == nil)
        return NO;

    objects = [[objects copy] autorelease];

    NSMutableArray *uris = [NSMutableArray array];

    for(NSManagedObject *object in objects)
        [uris addObject:[[[object objectID] URIRepresentation] absoluteString]];

    NSArray *names = [self _cachedSectionNamesForURIs:uris];

    if(names == nil) {
        names = [self _sectionNamesForObjects:objects];
        [self _writeCacheWithURIs:uris sectionNames:names];
    }

    NSArray *sections = [self _sectionsForObjects:objects sectionNames:names];

    if(_delegate != nil && [_delegate respondsToSelector:@selector(controller:sectionIndexTitleForSectionName:)]) {
        for(_NSFetchedResultsSectionInfo *info in sections) {
            if([[info name] length] != 0)
                [info setIndexTitle:[_delegate controller:self sectionIndexTitleForSectionName:[info name]]];
        }
    }

    [_fetchedObjects release];
    _fetchedObjects = [objects retain];
    [_sections release];
    _sections = [sections copy];

    return YES;
}

- (NSIndexPath *)_indexPathForObject:(id)object inSections:(NSArray *)sections {
    NSUInteger section = 0;

    for(id <NSFetchedResultsSectionInfo> info in sections) {
        NSUInteger row = [[info objects] indexOfObjectIdenticalTo:object];

        if(row != NSNotFound) {
            NSUInteger indexes[2] = { section, row };
            return [NSIndexPath indexPathWithIndexes:indexes length:2];
        }
        section++;
    }
    return nil;
}

- (void)_contextDidSave:(NSNotification *)notification {
    id delegate = _delegate;

    if(delegate == nil || _fetchedObjects == nil)
        return;

    NSArray *oldObjects = [[_fetchedObjects retain] autorelease];
    NSArray *oldSections = [[_sections retain] autorelease];

    if(![self performFetch:NULL])
        return;

    NSArray *newObjects = _fetchedObjects;
    NSArray *newSections = _sections;
    NSSet *updated = [NSSet setWithArray:[[notification userInfo] objectForKey:NSUpdatedObjectsKey]];

    if([delegate respondsToSelector:@selector(controllerWillChangeContent:)])
        [delegate controllerWillChangeContent:self];

    if([delegate respondsToSelector:@selector(controller:didChangeSection:atIndex:forChangeType:)]) {
        NSUInteger index = 0;

        for(id <NSFetchedResultsSectionInfo> section in oldSections) {
            BOOL found = NO;

            for(id <NSFetchedResultsSectionInfo> check in newSections)
                if([[check name] isEqual:[section name]]) { found = YES; break; }
            if(!found)
                [delegate controller:self didChangeSection:section atIndex:index forChangeType:NSFetchedResultsChangeDelete];
            index++;
        }
        index = 0;
        for(id <NSFetchedResultsSectionInfo> section in newSections) {
            BOOL found = NO;

            for(id <NSFetchedResultsSectionInfo> check in oldSections)
                if([[check name] isEqual:[section name]]) { found = YES; break; }
            if(!found)
                [delegate controller:self didChangeSection:section atIndex:index forChangeType:NSFetchedResultsChangeInsert];
            index++;
        }
    }

    if([delegate respondsToSelector:@selector(controller:didChangeObject:atIndexPath:forChangeType:newIndexPath:)]) {
        for(NSManagedObject *object in oldObjects) {
            NSIndexPath *oldPath = [self _indexPathForObject:object inSections:oldSections];
            NSIndexPath *newPath = [self _indexPathForObject:object inSections:newSections];

            if(newPath == nil)
                [delegate controller:self didChangeObject:object atIndexPath:oldPath forChangeType:NSFetchedResultsChangeDelete newIndexPath:nil];
            else if(![oldPath isEqual:newPath])
                [delegate controller:self didChangeObject:object atIndexPath:oldPath forChangeType:NSFetchedResultsChangeMove newIndexPath:newPath];
            else if([updated containsObject:object])
                [delegate controller:self didChangeObject:object atIndexPath:oldPath forChangeType:NSFetchedResultsChangeUpdate newIndexPath:newPath];
        }
        for(NSManagedObject *object in newObjects) {
            if([self _indexPathForObject:object inSections:oldSections] == nil)
                [delegate controller:self didChangeObject:object atIndexPath:nil forChangeType:NSFetchedResultsChangeInsert newIndexPath:[self _indexPathForObject:object inSections:newSections]];
        }
    }

    if([delegate respondsToSelector:@selector(controllerDidChangeContent:)])
        [delegate controllerDidChangeContent:self];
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
    return [self _indexPathForObject:object inSections:_sections];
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

- (NSInteger)sectionForSectionIndexTitle:(NSString *)title atIndex:(NSInteger)sectionIndex {
    NSArray *titles = [self sectionIndexTitles];

    if(sectionIndex < 0 || sectionIndex >= (NSInteger)[titles count] || ![[titles objectAtIndex:sectionIndex] isEqual:title])
        [NSException raise:NSInternalInconsistencyException format:@"Index title at %ld is not equal to '%@'", (long)sectionIndex, title];

    NSUInteger index = 0;

    for(id <NSFetchedResultsSectionInfo> info in _sections) {
        if([[info indexTitle] isEqual:title])
            return index;
        index++;
    }
    return -1;
}

+ (void)deleteCacheWithName:(NSString *)name {
    if(name != nil)
        [[NSFileManager defaultManager] removeItemAtPath:FRCCachePath(name) error:NULL];
}

@end
