/* Copyright (c) 2008 Dan Knapp
 
 Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 
 The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 
 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSDocument.h>
#import <AppKit/NSNib.h>
#import <Foundation/NSRaise.h>
#import "NSPersistentDocument.h"
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSPersistentStoreCoordinator.h>
#import <CoreData/NSManagedObjectModel.h>

@implementation NSPersistentDocument

- (id) init {
    self = [super init];
    if(self) {
        _context = [[NSManagedObjectContext alloc] init];
        NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
        NSPersistentStoreCoordinator *coordinator
	    = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel: model];
        [_context setPersistentStoreCoordinator: coordinator];
        [coordinator release];
        [model release];
    }
    return self;
}


- (void) dealloc {
    [_context release];
    [super dealloc];
}


- (NSManagedObjectContext *) managedObjectContext {
    return _context;
}


- (NSManagedObjectModel *) managedObjectModel {
    return [[_context persistentStoreCoordinator] managedObjectModel];
}


- (void) setManagedObjectContext: (NSManagedObjectContext *) managedObjectContext {
    if(_context==managedObjectContext)
        return;
    managedObjectContext=[managedObjectContext retain];
    [_context release];
    _context=managedObjectContext;
}


- (BOOL) configurePersistentStoreCoordinatorForURL: (NSURL *) url
                                            ofType: (NSString *) fileType
                                modelConfiguration: (NSString *) configuration
                                      storeOptions: (NSDictionary *) storeOptions
                                             error: (NSError **) error
{
    if(_context==nil)
        _context=[[NSManagedObjectContext alloc] init];
    NSPersistentStoreCoordinator *coordinator=[_context persistentStoreCoordinator];
    if(coordinator==nil){
        NSManagedObjectModel *model=[[NSManagedObjectModel alloc] init];
        coordinator=[[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
        [_context setPersistentStoreCoordinator:coordinator];
        [coordinator release];
        [model release];
    }
    NSString *storeType=[self persistentStoreTypeForFileType:fileType];
    id store=[coordinator addPersistentStoreWithType:storeType
                                      configuration:configuration
                                                URL:url
                                            options:storeOptions
                                              error:error];
    return store!=nil;
}


- (NSString *) persistentStoreTypeForFileType: (NSString *) fileType {
    (void)fileType;
    return NSSQLiteStoreType;
}


- (BOOL) hasUndoManager {
    return YES;
}


- (void) setHasUndoManager: (BOOL) flag {
    /* Ignored.  Always has an undo manager. */
}


- (void) setUndoManager: (NSUndoManager *) undoManager {
    /* Ignored.  Always uses the undo manager of its persistent context. */
    [super setUndoManager: undoManager];
    if([_context respondsToSelector:@selector(setUndoManager:)])
        [_context setUndoManager: undoManager];
}


- (BOOL)isDocumentEdited {
    return _context!=nil ? [_context hasChanges] : NO;
}


- (BOOL) readFromURL: (NSURL *) absoluteURL
              ofType: (NSString *) typeName
               error: (NSError **) outError
{
    if(![self configurePersistentStoreCoordinatorForURL:absoluteURL
                                                  ofType:typeName
                                      modelConfiguration:nil
                                            storeOptions:nil
                                                   error:outError])
        return NO;
    [self setFileURL:absoluteURL];
    [self setFileType:typeName];
    return YES;
}


- (BOOL) revertToContentsOfURL: (NSURL *) inAbsoluteURL
                        ofType: (NSString *) inTypeName
                         error: (NSError **) outError
{
    if(_context!=nil)
        [_context rollback];
    return [self readFromURL:inAbsoluteURL ofType:inTypeName error:outError];
}


- (BOOL) writeToURL: (NSURL *) absoluteURL
             ofType: (NSString *) typeName
   forSaveOperation: (NSSaveOperationType) saveOperation
originalContentsURL: (NSURL *) absoluteOriginalContentsURL
              error: (NSError **) error
{
    (void)typeName;
    (void)saveOperation;
    (void)absoluteOriginalContentsURL;
    if(_context==nil)
        return YES;
    if(![_context save:error])
        return NO;
    if(absoluteURL!=nil){
        [self setFileURL:absoluteURL];
    }
    return YES;
}

@end
