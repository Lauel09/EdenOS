/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSDocument.h>
#import <AppKit/NSDocumentController.h>
#import <AppKit/NSWindowController.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSSavePanel.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSFileWrapper.h>
#import <AppKit/NSPrintOperation.h>
#import <AppKit/NSPageLayout.h>
#import <AppKit/NSPrintInfo.h>
#import <AppKit/NSRaise.h>
#import <Foundation/FoundationErrors.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <objc/runtime.h>
#import "NSKeyValueBinding/NSObject+BindingSupport.h"

static char kNSDocumentLastSavePanelHiddenKey;
static char kNSDocumentLastSavePanelTypeKey;

@interface NSDocument ()
- (BOOL)_edenHasUnautosavedChanges;
- (void)_edenSetHasUnautosavedChanges:(BOOL)flag;
- (NSString *)_edenAutosavingExtension;
- (NSURL *)_edenAutosaveDirectoryURLWithError:(NSError **)error;
- (NSURL *)_edenUntitledAutosaveURLWithError:(NSError **)error;
- (NSURL *)_edenAutosaveElsewhereURLForSavedDocument;
- (void)_edenPresentMovePanelWithTitle:(NSString *)title completionHandler:(void (^)(BOOL didMove))completionHandler;
@end

static void _edenNotifyDocumentDelegate(id delegate, SEL selector, NSDocument *document,
                                        BOOL shouldClose, void *info) {
    if (delegate == nil || selector == NULL || ![delegate respondsToSelector:selector])
        return;

    void (*delegateMethod)(id, SEL, id, BOOL, void *) =
        (void (*)(id, SEL, id, BOOL, void *))[delegate methodForSelector:selector];
    delegateMethod(delegate, selector, document, shouldClose, info);
}

@interface EdenDocumentCloseResult : NSObject {
@public
    BOOL received;
    BOOL shouldClose;
}
- (void)document:(NSDocument *)document shouldClose:(BOOL)flag contextInfo:(void *)info;
@end

@implementation EdenDocumentCloseResult
- (void)document:(NSDocument *)document shouldClose:(BOOL)flag contextInfo:(void *)info {
    (void)document;
    (void)info;
    received = YES;
    shouldClose = flag;
    [self release];
}
@end

@implementation NSDocument

static int untitled_document_number = 0;
static char kNSDocumentLockedKey;
static char kNSDocumentUnautosavedKey;

+(NSArray *)readableTypes {
   int             i;
   NSArray        *knownDocTypes = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleDocumentTypes"];
   NSMutableArray *readableTypes = [NSMutableArray array];
   NSDictionary   *typeDict;
   NSString       *typeName, *typeRole;

   for (i = 0; i < (int)[knownDocTypes count]; i++)
   {
      typeDict = [knownDocTypes objectAtIndex:i];
      typeRole = [typeDict objectForKey:@"CFBundleTypeRole"];
      if (NSClassFromString((NSString *)[typeDict objectForKey:@"NSDocumentClass"]) == self &&
          ([typeRole isEqualToString:@"Viewer"] || [typeRole isEqualToString:@"Editor"]))
      {
         typeName = [typeDict objectForKey:@"CFBundleTypeName"];
         if (typeName)
            [readableTypes addObject:typeName];
      }
   }

   return [NSArray arrayWithArray:readableTypes];
}

+(NSArray *)writableTypes {
   int             i;
   NSArray        *knownDocTypes = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleDocumentTypes"];
   NSMutableArray *writableTypes = [NSMutableArray array];
   NSDictionary   *typeDict;
   NSString       *typeName;

   for (i = 0; i < (int)[knownDocTypes count]; i++)
   {
      typeDict  = [knownDocTypes objectAtIndex:i];
      if (NSClassFromString((NSString *)[typeDict objectForKey:@"NSDocumentClass"]) == self &&
          [(NSString *)[typeDict objectForKey:@"CFBundleTypeRole"] isEqualToString:@"Editor"])
      {
         typeName = [typeDict objectForKey:@"CFBundleTypeName"];
         if (typeName)
            [writableTypes addObject:typeName];
      }
   }

   return [NSArray arrayWithArray:writableTypes];
}

+(BOOL)autosavesInPlace { return NO; }
+(BOOL)preservesVersions { return NO; }
+(BOOL)autosavesDrafts { return NO; }
+(BOOL)canConcurrentlyReadDocumentsOfType:(NSString *)typeName {
   (void)typeName;
   // MACOS-NOOP: default NSDocument returns NO for every type.
   return NO;
}

+(BOOL)isNativeType:(NSString *)type {
   BOOL          result = NO;
   int           i;
   NSArray      *knownDocTypes = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleDocumentTypes"];
   NSDictionary *typeDict;

   for (i = 0; i < (int)[knownDocTypes count]; i++)
   {
      typeDict = [knownDocTypes objectAtIndex:i];
      result  |= NSClassFromString((NSString *)[typeDict objectForKey:@"NSDocumentClass"]) == self &&
                 [(NSString *)[typeDict objectForKey:@"CFBundleTypeRole"] isEqualToString:@"Editor"] &&
                 [(NSString *)[typeDict objectForKey:@"CFBundleTypeName"] isEqualToString:type];
   }

   return result;
}

-(BOOL)_isSelectorOverridden:(SEL)selector {
   IMP mine=[NSDocument instanceMethodForSelector:selector];
   IMP theirs=[self methodForSelector:selector];

   return (mine!=theirs)?YES:NO;
}

-(id)init {
  self = [super init];
  if (self)
    {
      _windowControllers=[NSMutableArray new];
      _fileURL=nil;
      _fileType=nil;
      _changeCount=0;
      _untitledNumber=untitled_document_number++;
      _hasUndoManager=YES;
      _activeEditors=[NSMutableArray new];
    }
  return self;
}

-(id)initWithType:(NSString *)type error:(NSError **)error {
   [self init];
   [self setFileType:type];
   return self;
}

-(void)_updateFileModificationDate
{
  NSFileManager * fileManager = [NSFileManager defaultManager];
  NSString * path = [_fileURL path];
  NSDictionary * attributes = [fileManager fileAttributesAtPath:path traverseLink:YES];
  [self setFileModificationDate:[attributes objectForKey:NSFileModificationDate]];
}

-(id)initWithContentsOfURL:(NSURL *)url ofType:(NSString *)type error:(NSError **)error {
   if([self _isSelectorOverridden:@selector(initWithContentsOfFile:ofType:)]){
    if([self initWithContentsOfFile:[url path] ofType:type]==nil)
     return nil;
   }
   else {
    [self init];
       [self setFileURL:url];
       [self setFileType:type];
    if(![self readFromURL:url ofType:type error:error]){
     [self dealloc];
     return nil;
    }
   }
   [self _updateFileModificationDate];
   return self;
}

-(id)initForURL:(NSURL *)url withContentsOfURL:(NSURL *)contentsURL ofType:(NSString *)type error:(NSError **)error {
   [self init];
    [self setFileURL:url];
    [self setFileType:type];
   if(contentsURL!=nil){
    if(![self readFromURL:contentsURL ofType:type error:error]){
     [self dealloc];
     return nil;
    }
   }
   [self _updateFileModificationDate];
   return self;
}

-(void)dealloc
{
  [[NSNotificationCenter defaultCenter] removeObserver:self];

  [_windowControllers release];
  [_fileURL release];
  [_fileType release];
  [_fileModificationDate release];
  [_lastComponentOfFileName release];
  [_autosavedContentsFileURL release];
  [_printInfo release];
  [_undoManager release];
  [_activeEditors release];

  [super dealloc];
}

-(NSURL *)autosavedContentsFileURL {
   return _autosavedContentsFileURL;
}

-(NSDate *)fileModificationDate {
   return _fileModificationDate;
}

-(NSURL *)fileURL {
   return _fileURL;
}

-(NSPrintInfo *)printInfo {
    return _printInfo?_printInfo:[NSPrintInfo sharedPrintInfo];
}

-(NSString *)fileType {
   return _fileType;
}

-(BOOL)hasUndoManager {
    return _hasUndoManager;
}


-(NSUndoManager *)undoManager {
    if (_undoManager == nil && _hasUndoManager == YES) {
        [self setUndoManager:[NSUndoManager new]];
        [_undoManager beginUndoGrouping];
    }

    return _undoManager;
}

-(void)setAutosavedContentsFileURL:(NSURL *)url {
   url=[url copy];
   [_autosavedContentsFileURL release];
   _autosavedContentsFileURL=url;
}

-(void)setFileModificationDate:(NSDate *)value {
   value=[value copy];
   [_fileModificationDate release];
   _fileModificationDate=value;
}

-(void)setFileURL:(NSURL *)url {
   url=[url copy];
   [_fileURL release];
   _fileURL=url;
   [_windowControllers makeObjectsPerformSelector:@selector(synchronizeWindowTitleWithDocumentName)];
}

-(void)setPrintInfo:(NSPrintInfo *)value {
    value=[value copy];
   [_printInfo release];
   _printInfo=value;
}

-(void)setFileType:(NSString *)type {
   type=[type copy];
   [_fileType release];
   _fileType=type;
}

-(void)setHasUndoManager:(BOOL)flag {
    _hasUndoManager = flag;
    if (flag == YES && _undoManager == nil)
        [self undoManager];
    else if (flag == NO && _undoManager != nil)
        [self setUndoManager:nil];
}

-(void)setUndoManager:(NSUndoManager *)undoManager {
    if (_undoManager != nil) {
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSUndoManagerDidUndoChangeNotification
                                                      object:_undoManager];
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSUndoManagerDidRedoChangeNotification
                                                      object:_undoManager];
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSUndoManagerWillCloseUndoGroupNotification
                                                      object:_undoManager];
        [_undoManager release];
    }

    _undoManager = [undoManager retain];

    if (undoManager) {
        // Only add observers if we have an undoManager we're concerned about
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_undoManagerDidUndoChange:)
                                                     name:NSUndoManagerDidUndoChangeNotification
                                                   object:_undoManager];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_undoManagerDidRedoChange:)
                                                     name:NSUndoManagerDidRedoChangeNotification
                                                   object:_undoManager];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(_undoManagerDidCloseGroup:)
                                                     name:NSUndoManagerWillCloseUndoGroupNotification
                                                   object:_undoManager];
    }
}

-(NSUndoManager *)windowWillReturnUndoManager:(NSWindow *)window {
    if (_hasUndoManager)
        return [self undoManager];

    return nil;
}

-(BOOL)_edenHasUnautosavedChanges {
   NSNumber *flag = objc_getAssociatedObject(self, &kNSDocumentUnautosavedKey);
   return flag ? [flag boolValue] : NO;
}

-(void)_edenSetHasUnautosavedChanges:(BOOL)flag {
   objc_setAssociatedObject(self, &kNSDocumentUnautosavedKey,
                            flag ? [NSNumber numberWithBool:YES] : nil,
                            OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)hasUnautosavedChanges {
   return [self _edenHasUnautosavedChanges];
}

-(NSString *)autosavingFileType {
   return [self fileType];
}

-(void)setLastComponentOfFileName:(NSString *)name {
   name=[name copy];
   [_lastComponentOfFileName release];
   _lastComponentOfFileName=name;
}

-(NSString *)windowNibName {
   return nil;
}

-(void)setWindow:(NSWindow *)window {
   [[_windowControllers objectAtIndex:0] setWindow:window];
}

-(void)windowControllerDidLoadNib:(NSWindowController *)controller {
   // do nothing
}

-(void)windowControllerWillLoadNib:(NSWindowController *)controller {
   // do nothing
}

-(void)showWindows {
   [_windowControllers makeObjectsPerformSelector:@selector(showWindow:) withObject:self];
}

-(void)makeWindowControllers {
   NSString *nibName=[self windowNibName];

   if(nibName!=nil){
    NSWindowController *controller=[[[NSWindowController alloc] initWithWindowNibName:nibName owner:self] autorelease];

    [self addWindowController:controller];
   }
}

-(NSArray *)windowControllers {
   return _windowControllers;
}

-(void)addWindowController:(NSWindowController *)controller {
   [_windowControllers addObject:controller];
   if([controller document]==nil)
    [controller setDocument:self];
}

-(void)removeWindowController:(NSWindowController *)controller  {
   [controller setDocument:nil];
   [_windowControllers removeObjectIdenticalTo:controller];
}

-(NSString *)displayName
{
  if(_fileURL==nil)
    {
      if ([_lastComponentOfFileName length] > 0) {
        return _lastComponentOfFileName;
      }
        NSString* untitledName = NSLocalizedStringFromTableInBundle(@"Untitled", nil, [NSBundle bundleForClass: [NSDocument class]], @"The name of a untitled document");
      if(_untitledNumber != 0)
        return [NSString stringWithFormat:@"%@ %d", untitledName, _untitledNumber];
      else
        return untitledName;
    }
  else
    {
      return [[NSFileManager defaultManager] displayNameAtPath:[_fileURL path]];
    }
}

-(NSWindow *)windowForSheet {
   if([_windowControllers count]>0){
    NSWindow *check=[[_windowControllers objectAtIndex:0] window];

    if(check!=nil)
     return check;
   }

   return [NSApp mainWindow];
}

-(BOOL)isDocumentEdited {
   return _changeCount != 0 || [_activeEditors count] > 0;
}

-(BOOL)isInViewingMode { return NO; }
-(BOOL)isBrowsingVersions { return NO; }
-(BOOL)isDraft { return NO; }

-(BOOL)isLocked {
   if (_fileURL != nil) {
      NSDictionary *attributes = [[NSFileManager defaultManager]
          attributesOfItemAtPath:[_fileURL path] error:NULL];
      if (attributes != nil) {
         return [[attributes objectForKey:NSFileImmutable] boolValue];
      }
   }
   NSNumber *locked = objc_getAssociatedObject(self, &kNSDocumentLockedKey);
   return locked ? [locked boolValue] : NO;
}

-(id)changeCountTokenForSaveOperation:(NSSaveOperationType)operation {
   (void)operation;
   return [NSNumber numberWithInt:_changeCount];
}

-(void)updateChangeCountWithToken:(id)token forSaveOperation:(NSSaveOperationType)operation {
   (void)operation;
   if ([token isKindOfClass:[NSNumber class]]) {
      _changeCount = [token intValue];
   }
}

-(BOOL)canAsynchronouslyWriteToURL:(NSURL *)url ofType:(NSString *)type forSaveOperation:(NSSaveOperationType)operation {
   (void)url; (void)type; (void)operation;
   // MACOS-NOOP: default NSDocument returns NO.
   return NO;
}

-(void)duplicateDocument:(id)sender {
   (void)sender;
   NSError *error = nil;
   NSDocument *copy = [self duplicateAndReturnError:&error];
   if (copy == nil) {
      if (error != nil) {
         [self presentError:error modalForWindow:[self windowForSheet] delegate:nil didPresentSelector:NULL contextInfo:NULL];
      }
      return;
   }
   [copy makeWindowControllers];
   [copy showWindows];
}
-(id)duplicateAndReturnError:(NSError **)error {
   if (error) *error = nil;
   NSError *localError = nil;
   NSString *type = [self fileType];
   if ([type length] == 0) type = [self autosavingFileType];
   if ([type length] == 0) {
      if (error) *error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileReadUnknownError userInfo:nil];
      return nil;
   }
   NSURL *contentsURL = [self _edenUntitledAutosaveURLWithError:&localError];
   if (contentsURL == nil) {
      if (error) *error = localError;
      return nil;
   }
   if (![self writeSafelyToURL:contentsURL
                        ofType:type
              forSaveOperation:NSAutosaveElsewhereOperation
                         error:&localError]) {
      [[NSFileManager defaultManager] removeItemAtURL:contentsURL error:NULL];
      if (error) *error = localError;
      return nil;
   }
   NSString *copyName = nil;
   if (_fileURL != nil) {
      NSString *baseName = [self displayName];
      NSString *stem = [baseName stringByDeletingPathExtension];
      if ([stem length] == 0) stem = baseName;
      if ([stem length] > 0) copyName = [stem stringByAppendingString:@" copy"];
   }
   NSDocument *copy =
       [[NSDocumentController sharedDocumentController] duplicateDocumentWithContentsOfURL:contentsURL
                                                                                   copying:NO
                                                                               displayName:copyName
                                                                                     error:&localError];
   if (copy == nil) {
      [[NSFileManager defaultManager] removeItemAtURL:contentsURL error:NULL];
      if (error) *error = localError;
   }
   return copy;
}
-(void)renameDocument:(id)sender {
   (void)sender;
   [self _edenPresentMovePanelWithTitle:@"Rename" completionHandler:nil];
}
-(void)moveDocument:(id)sender {
   (void)sender;
   [self moveDocumentWithCompletionHandler:nil];
}
-(void)moveDocumentWithCompletionHandler:(void (^)(BOOL didMove))completionHandler {
   [self _edenPresentMovePanelWithTitle:@"Move" completionHandler:completionHandler];
}
-(void)lockDocument:(id)sender {
   [self lockDocumentWithCompletionHandler:NULL];
}
-(void)unlockDocument:(id)sender {
   [self unlockDocumentWithCompletionHandler:NULL];
}
-(void)lockDocumentWithCompletionHandler:(void (^)(BOOL didLock))completionHandler {
   BOOL didLock = NO;
   if (_fileURL != nil) {
      NSFileManager *fileManager = [NSFileManager defaultManager];
      if ([self isLocked]) {
         didLock = YES;
      } else if ([fileManager attributesOfItemAtPath:[_fileURL path] error:NULL] != nil) {
         didLock = [fileManager setAttributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSFileImmutable]
                                       ofItemAtPath:[_fileURL path]
                                              error:NULL];
      }
   }
   if (didLock) {
      objc_setAssociatedObject(self, &kNSDocumentLockedKey, [NSNumber numberWithBool:YES],
                               OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   if (completionHandler) {
      completionHandler(didLock);
   }
}
-(void)unlockDocumentWithCompletionHandler:(void (^)(BOOL didUnlock))completionHandler {
   BOOL didUnlock = NO;
   if (_fileURL == nil) {
      didUnlock = ![self isLocked];
   } else {
      NSFileManager *fileManager = [NSFileManager defaultManager];
      if ([fileManager attributesOfItemAtPath:[_fileURL path] error:NULL] != nil) {
         didUnlock = [fileManager setAttributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithBool:NO] forKey:NSFileImmutable]
                                        ofItemAtPath:[_fileURL path]
                                               error:NULL];
      } else {
         didUnlock = ![self isLocked];
      }
   }
   if (didUnlock) {
      objc_setAssociatedObject(self, &kNSDocumentLockedKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   if (completionHandler) {
      completionHandler(didUnlock);
   }
}
-(void)moveToURL:(NSURL *)url completionHandler:(void (^)(NSError *error))completionHandler {
   NSError *error = nil;
   if (url == nil) {
      error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
   } else if (_fileURL == nil) {
      [self saveToURL:url
               ofType:[self fileType]
     forSaveOperation:NSSaveAsOperation
    completionHandler:^(NSError *saveError) {
       if (completionHandler) completionHandler(saveError);
    }];
      return;
   } else if (![_fileURL isEqual:url]) {
      NSFileManager *fileManager = [NSFileManager defaultManager];
      if ([fileManager fileExistsAtPath:[url path]]) {
         if (![fileManager removeItemAtURL:url error:&error]) {
            if (completionHandler) completionHandler(error);
            return;
         }
      }
      if ([fileManager moveItemAtURL:_fileURL toURL:url error:&error]) {
         [self setFileURL:url];
         [self _updateFileModificationDate];
      }
   }
   if (completionHandler) {
      completionHandler(error);
   }
}
-(NSString *)_edenAutosavingExtension {
   NSString *type = [self autosavingFileType];
   if ([type length] == 0) type = [self fileType];
   if ([type length] == 0) return nil;
   if ([type rangeOfString:@"."].location == NSNotFound) {
      NSArray *extensions = [[NSDocumentController sharedDocumentController] fileExtensionsFromType:type];
      if ([extensions count] > 0) return [extensions objectAtIndex:0];
      return nil;
   }
   UTType *utType = [UTType typeWithIdentifier:type];
   NSString *extension = utType.preferredFilenameExtension;
   return [extension length] > 0 ? extension : nil;
}
-(NSURL *)_edenAutosaveDirectoryURLWithError:(NSError **)error {
   NSString *directory = [[[NSHomeDirectory() stringByAppendingPathComponent:@"Library"]
       stringByAppendingPathComponent:@"Autosave Information"] copy];
   NSFileManager *fileManager = [NSFileManager defaultManager];
   if (![fileManager fileExistsAtPath:directory]) {
      if (![fileManager createDirectoryAtPath:directory
                  withIntermediateDirectories:YES
                                   attributes:nil
                                        error:error]) {
         [directory release];
         return nil;
      }
   }
   NSURL *result = [NSURL fileURLWithPath:directory isDirectory:YES];
   [directory release];
   return result;
}
-(NSURL *)_edenUntitledAutosaveURLWithError:(NSError **)error {
   NSURL *directoryURL = [self _edenAutosaveDirectoryURLWithError:error];
   if (directoryURL == nil) return nil;
   NSString *applicationName = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleName"];
   if ([applicationName length] == 0) applicationName = [[NSProcessInfo processInfo] processName];
   if ([applicationName length] == 0) applicationName = @"Untitled";
   NSString *baseName = [NSString stringWithFormat:@"Unsaved %@ Document", applicationName];
   NSString *extension = [self _edenAutosavingExtension];
   NSFileManager *fileManager = [NSFileManager defaultManager];
   for (NSUInteger number = 1;; number++) {
      NSString *name = number == 1 ? baseName : [baseName stringByAppendingFormat:@" %lu", (unsigned long)number];
      if ([extension length] > 0) name = [name stringByAppendingPathExtension:extension];
      NSString *path = [[directoryURL path] stringByAppendingPathComponent:name];
      if (![fileManager fileExistsAtPath:path]) {
         return [NSURL fileURLWithPath:path];
      }
   }
}
-(NSURL *)_edenAutosaveElsewhereURLForSavedDocument {
   NSString *path = [_fileURL path];
   NSString *directory = [path stringByDeletingLastPathComponent];
   NSString *stem = [[path lastPathComponent] stringByDeletingPathExtension];
   if ([stem length] == 0) stem = [path lastPathComponent];
   NSString *name = [stem stringByAppendingString:@" (Autosaved)"];
   NSString *extension = [self _edenAutosavingExtension];
   if ([extension length] > 0) name = [name stringByAppendingPathExtension:extension];
   return [NSURL fileURLWithPath:[directory stringByAppendingPathComponent:name]];
}
-(void)autosaveWithImplicitCancellability:(BOOL)cancellable completionHandler:(void (^)(NSError *error))completionHandler {
   (void)cancellable;
   NSError *error = nil;
   if (![self hasUnautosavedChanges]) {
      if (completionHandler) completionHandler(nil);
      return;
   }
   NSString *type = [self autosavingFileType];
   if (type == nil) {
      type = [self fileType];
   }
   NSSaveOperationType operation;
   NSURL *target = nil;
   if ([[self class] autosavesInPlace] && [self fileURL] != nil) {
      operation = NSAutosaveInPlaceOperation;
      target = [self fileURL];
   } else {
      operation = NSAutosaveElsewhereOperation;
      target = [self autosavedContentsFileURL];
      if (target == nil) {
         if ([self fileURL] != nil) {
            target = [self _edenAutosaveElsewhereURLForSavedDocument];
         } else {
            target = [self _edenUntitledAutosaveURLWithError:&error];
         }
      }
   }
   if (target == nil && error == nil) {
      error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileNoSuchFileError userInfo:nil];
   }
   if (error == nil) {
      if (![self saveToURL:target ofType:type forSaveOperation:operation error:&error] && error == nil) {
         error = [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileWriteUnknownError userInfo:nil];
      }
   }
   if (completionHandler) {
      completionHandler(error);
   }
}
-(void)_edenPresentMovePanelWithTitle:(NSString *)title completionHandler:(void (^)(BOOL didMove))completionHandler {
   if (_fileURL == nil) {
      [self runModalSavePanelForSaveOperation:NSSaveAsOperation delegate:nil didSaveSelector:NULL contextInfo:NULL];
      if (completionHandler) completionHandler(_fileURL != nil);
      return;
   }
   NSString *path = [_fileURL path];
   NSSavePanel *savePanel = [NSSavePanel savePanel];
   [savePanel setTitle:title];
   if ([self prepareSavePanel:savePanel] == NO) {
      if (completionHandler) completionHandler(NO);
      return;
   }
   [savePanel setNameFieldStringValue:[path lastPathComponent]];
   int result = [savePanel runModalForDirectory:[path stringByDeletingLastPathComponent]
                                           file:[path lastPathComponent]];
   if (result == 0) {
      if (completionHandler) completionHandler(NO);
      return;
   }
   NSString *savePath = [savePanel filename];
   if (![savePath isAbsolutePath]) {
      savePath = [[path stringByDeletingLastPathComponent] stringByAppendingPathComponent:savePath];
   }
   [self moveToURL:[NSURL fileURLWithPath:savePath]
  completionHandler:^(NSError *error) {
     if (error != nil) [self presentError:error];
     if (completionHandler) completionHandler(error == nil);
  }];
}
-(void)saveToURL:(NSURL *)url ofType:(NSString *)type forSaveOperation:(NSSaveOperationType)operation completionHandler:(void (^)(NSError *error))completionHandler {
   NSError *error = nil;
   BOOL ok = [self saveToURL:url ofType:type forSaveOperation:operation error:&error];
   if (completionHandler) completionHandler(ok ? nil : error);
}
-(void)performActivityWithSynchronousWaiting:(BOOL)waitSynchronously usingBlock:(void (^)(void (^completionHandler)(void)))block {
   (void)waitSynchronously;
   if (block) block(^{});
}
-(void)continueAsynchronousWorkOnMainThreadUsingBlock:(void (^)(void))block {
   if (block) block();
}
-(void)unblockUserInteraction { }
-(void)setActionName:(NSString *)actionName {
   if (actionName != nil) {
      [[self undoManager] setActionName:actionName];
   }
}
+(NSArray *)restorableStateKeyPaths { return [NSArray array]; }
+(NSArray *)allowedClassesForRestorableStateKeyPath:(NSString *)keyPath { (void)keyPath; return [NSArray array]; }
-(void)encodeRestorableStateWithCoder:(NSCoder *)coder {
   if (coder == nil) return;
   [coder encodeObject:_fileURL forKey:@"NSDocumentFileURL"];
   [coder encodeObject:_fileType forKey:@"NSDocumentFileType"];
   [coder encodeObject:_lastComponentOfFileName forKey:@"NSDocumentLastComponentOfFileName"];
   [coder encodeObject:_autosavedContentsFileURL forKey:@"NSDocumentAutosavedContentsFileURL"];
   [coder encodeInteger:_changeCount forKey:@"NSDocumentChangeCount"];
}
-(void)encodeRestorableStateWithCoder:(NSCoder *)coder backgroundQueue:(NSOperationQueue *)queue {
   if (queue != nil) {
      [queue addOperationWithBlock:^{
         [self encodeRestorableStateWithCoder:coder];
      }];
   } else {
      [self encodeRestorableStateWithCoder:coder];
   }
}
-(void)restoreStateWithCoder:(NSCoder *)coder {
   if (coder == nil) return;
   NSURL *fileURL = [coder decodeObjectForKey:@"NSDocumentFileURL"];
   NSString *fileType = [coder decodeObjectForKey:@"NSDocumentFileType"];
   NSString *lastComponent = [coder decodeObjectForKey:@"NSDocumentLastComponentOfFileName"];
   NSURL *autosavedURL = [coder decodeObjectForKey:@"NSDocumentAutosavedContentsFileURL"];
   if (fileURL != nil) [self setFileURL:fileURL];
   if (fileType != nil) [self setFileType:fileType];
   if (lastComponent != nil) [self setLastComponentOfFileName:lastComponent];
   if (autosavedURL != nil) [self setAutosavedContentsFileURL:autosavedURL];
   _changeCount = (int)[coder decodeIntegerForKey:@"NSDocumentChangeCount"];
}
-(void)invalidateRestorableState {
   for(NSWindowController *controller in _windowControllers){
      if([controller respondsToSelector:@selector(invalidateRestorableState)])
         [controller invalidateRestorableState];
   }
}
-(void)restoreDocumentWindowWithIdentifier:(NSString *)identifier state:(NSCoder *)state completionHandler:(void (^)(NSWindow *window, NSError *error))completionHandler {
   (void)identifier; (void)state;
   if (completionHandler) completionHandler(nil, nil);
}

-(void)updateChangeCount:(NSDocumentChangeType)changeType {
   int count=[_windowControllers count];
   NSDocumentChangeType kind = (NSDocumentChangeType)((NSUInteger)changeType & ~(NSUInteger)NSChangeDiscardable);

   switch(kind){
    case NSChangeDone:
     _changeCount++;
     [self _edenSetHasUnautosavedChanges:YES];
     break;

    case NSChangeUndone:
     _changeCount--;
     [self _edenSetHasUnautosavedChanges:YES];
     break;

    case NSChangeCleared:
     _changeCount=0;
     [self _edenSetHasUnautosavedChanges:NO];
     [self _updateFileModificationDate]; // Since file was just saved or reverted
     break;

    case NSChangeReadOtherContents:
     break;
    case NSChangeAutosaved:
     [self _edenSetHasUnautosavedChanges:NO];
     break;
    default:
     break;
   }

   BOOL edited = [self isDocumentEdited];
   while(--count>=0)
    [[_windowControllers objectAtIndex:count] setDocumentEdited:edited];
}

-(BOOL)readFromData:(NSData *)data ofType:(NSString *)type error:(NSError **)error {
   if([self _isSelectorOverridden:@selector(loadDataRepresentation:ofType:)])
    return [self loadDataRepresentation:data ofType:type];
   else {
    [NSException raise:NSInternalInconsistencyException format:@"-[%@ %s]",[self class],sel_getName(_cmd)];
    return NO;
   }
}

-(BOOL)readFromFileWrapper:(NSFileWrapper *)fileWrapper ofType:(NSString *)type error:(NSError **)error {
   if([self _isSelectorOverridden:@selector(loadFileWrapperRepresentation:ofType:)])
    return [self loadFileWrapperRepresentation:fileWrapper ofType:type];
   else
    return [self readFromData:[fileWrapper regularFileContents] ofType:type error:error];
}

-(BOOL)readFromURL:(NSURL *)url ofType:(NSString *)type error:(NSError **)error {
   if([url isFileURL]){
    if([self _isSelectorOverridden:@selector(readFromFile:ofType:)]){
     return [self readFromFile:[url path] ofType:type];
    }
    else {
     NSFileWrapper *fileWrapper=[[[NSFileWrapper alloc] initWithPath:[url path]] autorelease];

     return [self readFromFileWrapper:fileWrapper ofType:type error:error];
    }
   }

   return NO;
}

-(BOOL)revertToContentsOfURL:(NSURL *)url ofType:(NSString *)type error:(NSError **)error {
   if(![self readFromURL:url ofType:type error:error])
    return NO;

   [self updateChangeCount:NSChangeCleared];
   return YES;
}


-(NSData *)dataOfType:(NSString *)type error:(NSError **)error {
   if([self _isSelectorOverridden:@selector(dataRepresentationOfType:)])
    return [self dataRepresentationOfType:type];

   [NSException raise:NSInternalInconsistencyException format:@"-[%@ %s]",[self class],sel_getName(_cmd)];
   return nil;
}

-(NSFileWrapper *)fileWrapperOfType:(NSString *)type error:(NSError **)error {
   if([self _isSelectorOverridden:@selector(fileWrapperRepresentationOfType:)])
    return [self fileWrapperRepresentationOfType:type];
   else {
    NSData *data=[self dataOfType:type error:error];

    if(data==nil)
     return nil;

    return [[[NSFileWrapper alloc] initRegularFileWithContents:data] autorelease];
   }
}

-(BOOL)writeToURL:(NSURL *)url ofType:(NSString *)type error:(NSError **)error {
   if([self _isSelectorOverridden:@selector(writeToFile:ofType:)]){
    return [self writeToFile:[url path] ofType:type];
   }
   else {
    NSFileWrapper *wrapper=[self fileWrapperOfType:type error:error];

    if(wrapper==nil)
     return NO;

    if(![wrapper writeToFile:[url path] atomically:YES updateFilenames:YES])
     return NO;

    return YES;
   }
}

-(BOOL)writeToURL:(NSURL *)url ofType:(NSString *)type forSaveOperation:(NSSaveOperationType)operation originalContentsURL:(NSURL *)contentsURL error:(NSError **)error {
    BOOL status = NO;
   if([self _isSelectorOverridden:@selector(writeToFile:ofType:originalFile:saveOperation:)]){
    status = [self writeToFile:[url path] ofType:type originalFile:[contentsURL path] saveOperation:operation];
   }
   else {
    status = [self writeToURL:url ofType:type error:error];
   }
    if (status == YES && [self fileURL] == nil) {
        // It's a new file that's been successfully saved to a url...
        // so note it for the open recent menu
        [[NSDocumentController sharedDocumentController] noteNewRecentDocumentURL: url];
    }
    return status;
}

-(BOOL)writeSafelyToURL:(NSURL *)url ofType:(NSString *)type forSaveOperation:(NSSaveOperationType)operation error:(NSError **)error {
   NSURL *originalContentsURL = [self fileURL];
   if(![self writeToURL:url ofType:type forSaveOperation:operation originalContentsURL:originalContentsURL error:error])
    return NO;

   NSDictionary *attributes=[self fileAttributesToWriteToURL:url ofType:type forSaveOperation:operation originalContentsURL:originalContentsURL error:error];

   if([attributes count])
    [[NSFileManager defaultManager] changeFileAttributes:attributes atPath:[url path]];

   return YES;
}

-(NSDictionary *)fileAttributesToWriteToURL:(NSURL *)url ofType:(NSString *)type forSaveOperation:(NSSaveOperationType)operation originalContentsURL:(NSURL *)contentsURL error:(NSError **)error {
   NSMutableDictionary *result=[NSMutableDictionary dictionary];


   return result;
}

-(BOOL)keepBackupFile {
   return NO;
}

-(void)autosaveDocumentWithDelegate:delegate didAutosaveSelector:(SEL)selector contextInfo:(void *)info {
   NSError *error=nil;
   BOOL success=[self writeToURL:[self autosavedContentsFileURL]
                         ofType:[self autosavingFileType]
               forSaveOperation:NSAutosaveOperation
            originalContentsURL:[self fileURL]
                          error:&error];
   if(success)
      [self updateChangeCount:NSChangeAutosaved];
   _edenNotifyDocumentDelegate(delegate,selector,self,success,info);
}


-(NSError *)willPresentError:(NSError *)error {
// do nothing
   return error;
}

-(BOOL)presentError:(NSError *)error {
    return [[NSDocumentController sharedDocumentController] presentError:[self willPresentError:error]];
}

-(void)presentError:(NSError *)error modalForWindow:(NSWindow *)window delegate:delegate didPresentSelector:(SEL)selector contextInfo:(void *)info {
    [[NSDocumentController sharedDocumentController] presentError:[self willPresentError:error] modalForWindow:window delegate:delegate didPresentSelector:selector contextInfo:info];
}


-(NSArray *)writableTypesForSaveOperation:(NSSaveOperationType)operation {
   NSArray *result=[[self class] writableTypes];

   if(operation==NSSaveToOperation){
    NSMutableArray *filtered=[NSMutableArray array];
    int             i,count=[result count];

    for(i=0;i<count;i++){
     NSString *check=[result objectAtIndex:i];

     if([[self class] isNativeType:check])
      [filtered addObject:check];
    }
    result=filtered;
   }

   return result;
}

-(BOOL)shouldRunSavePanelWithAccessoryView {
   return YES;
}

-(BOOL)prepareSavePanel:(NSSavePanel *)savePanel {
   return YES;
}

-(BOOL)fileNameExtensionWasHiddenInLastRunSavePanel {
   return [objc_getAssociatedObject(self,&kNSDocumentLastSavePanelHiddenKey) boolValue];
}

-(NSString *)fileTypeFromLastRunSavePanel {
   return objc_getAssociatedObject(self,&kNSDocumentLastSavePanelTypeKey);
}

-(void)runModalSavePanelForSaveOperation:(NSSaveOperationType)operation
                                delegate:delegate
                         didSaveSelector:(SEL)selector
                             contextInfo:(void *)context
{
    NSString * path = [_fileURL path];
    NSString * extension = [path pathExtension];
    if([extension length] == 0) {
        extension=[[[NSDocumentController sharedDocumentController] fileExtensionsFromType:[self fileType]] objectAtIndex:0];
    }
    NSSavePanel * savePanel = [NSSavePanel savePanel];
    [savePanel setRequiredFileType:extension];

#if 0
    // setAllowedFileTypes: is unimplemented - so don't call it.
    NSArray* writableTypes = [self writableTypesForSaveOperation: operation];
    [savePanel setAllowedFileTypes: writableTypes];
#endif

    if([self prepareSavePanel:savePanel] == NO) {
        // subclass was unable to prepare the save panel successfully
        _edenNotifyDocumentDelegate(delegate, selector, self, NO, context);
        return;
    }

    int saveResult;
    if (_fileURL) {
        // Suggest saving alongside the original file
        saveResult = [savePanel runModalForDirectory:[path stringByDeletingLastPathComponent]
                                                file:[path lastPathComponent]];
    } else {
        NSString *directory = [savePanel directory];
        if (directory == nil) {
            // Suggest saving in some reasonable directory
            directory = [[NSDocumentController sharedDocumentController] currentDirectory];
        }
        saveResult = [savePanel runModalForDirectory: directory
                                                file: [self displayName]];
    }
    if(saveResult) {
        NSString *savePath=[savePanel filename];
        NSString* saveExtension = [savePath pathExtension];
        NSString* fileType = [[NSDocumentController sharedDocumentController] typeFromFileExtension: saveExtension];

        [[NSUserDefaults standardUserDefaults] setObject:[savePath stringByDeletingLastPathComponent]
                                                  forKey:@"NSNavLastRootDirectory"];

        // Try the various saving methods that can be implemented by the document subclass
        if([self _isSelectorOverridden:@selector(saveToFile:saveOperation:delegate:didSaveSelector:contextInfo:)])
        {
            [self saveToFile:savePath
               saveOperation:operation
                    delegate:delegate
             didSaveSelector:selector
                 contextInfo:context];
        }
        else
        {
            [self saveToURL:[savePanel URL]
                     ofType: fileType
           forSaveOperation:operation
                   delegate:delegate
            didSaveSelector:selector
                contextInfo:context];
        }
    }
    else
    {
        // User cancelled the save panel...
        _edenNotifyDocumentDelegate(delegate, selector, self, NO, context);
    }
}

-(void)saveDocumentWithDelegate:delegate didSaveSelector:(SEL)selector contextInfo:(void *)info
{
    // First make sure there are no uncommitted changes
    for (id editor in [[_activeEditors copy] autorelease]) {
        [editor commitEditing];
    }

    // Do we already have a file on disk for this document?
    if (_fileURL != nil) {

      // Check if file has been changed by another process
      NSFileManager * fileManager = [NSFileManager defaultManager];
      NSString * path = [_fileURL path];
      NSDictionary * attributes = [fileManager fileAttributesAtPath:path traverseLink:YES];
      NSDate * dateModified = [attributes objectForKey:NSFileModificationDate];
      if (attributes != nil && _fileModificationDate != nil && dateModified != nil &&
          ![dateModified isEqualToDate:_fileModificationDate])
        {
          int result = NSRunAlertPanel([self displayName],
                                       NSLocalizedStringFromTableInBundle(@"Another user or process has changed this document's file on disk.\n\nIf you save now, those changes will be lost. Save anyway?", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                       NSLocalizedStringFromTableInBundle(@"Don't Save", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                       NSLocalizedStringFromTableInBundle(@"Save", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                       nil);
          if (result == NSAlertDefaultReturn)
            {
              // The user canceled the save operation.
              _edenNotifyDocumentDelegate(delegate, selector, self, NO, info);
              return;
            }
        }

      if([self _isSelectorOverridden:@selector(saveToFile:saveOperation:delegate:didSaveSelector:contextInfo:)])
        {
          [self saveToFile:[_fileURL path]
             saveOperation:NSSaveOperation
                  delegate:delegate
           didSaveSelector:selector
               contextInfo:info];
        }
      else
        {
          [self saveToURL:_fileURL
                   ofType:[self fileType]
         forSaveOperation:NSSaveOperation
                 delegate:delegate
          didSaveSelector:selector
              contextInfo:info];
        }
    }
  else
    {
      [self runModalSavePanelForSaveOperation:NSSaveOperation
                                     delegate:delegate
                              didSaveSelector:selector
                                  contextInfo:info];
    }
}

-(BOOL)saveToURL:(NSURL *)url ofType:(NSString *)type forSaveOperation:(NSSaveOperationType)operation error:(NSError **)error
{
    if(url==nil) {
        return NO;
    }
    else {
        BOOL success=[self writeSafelyToURL:url ofType:type forSaveOperation:operation error:error];

        if(success){
            if (operation == NSAutosaveElsewhereOperation) {
                [self setAutosavedContentsFileURL:url];
                [self updateChangeCount:NSChangeAutosaved];
            } else if (operation == NSAutosaveInPlaceOperation) {
                [self setFileType:type];
                [self setFileModificationDate:[NSDate date]];
                [self updateChangeCount:NSChangeCleared];
            } else if (operation == NSAutosaveAsOperation) {
                [self setFileURL:url];
                [self setFileType:type];
                [self setFileModificationDate:[NSDate date]];
                [self setAutosavedContentsFileURL:nil];
                [self updateChangeCount:NSChangeCleared];
            } else {
                if(operation!=NSSaveToOperation) {
                    [self setFileURL:url];
                    [self setFileType: type];
                    [self setFileModificationDate: [NSDate date]];
                    [self setAutosavedContentsFileURL:nil];
                }
                [self updateChangeCount:NSChangeCleared];
            }
        }
        return success;
    }
}

-(void)saveToURL:(NSURL *)url
          ofType:(NSString *)type
forSaveOperation:(NSSaveOperationType)operation
        delegate:delegate
 didSaveSelector:(SEL)selector
     contextInfo:(void *)info
{
  NSError * error = nil;
  BOOL success = [self saveToURL:url ofType:type forSaveOperation:operation error:&error];

  if (!success)
    {
      [self presentError:error];
    }

  _edenNotifyDocumentDelegate(delegate, selector, self, success, info);
}


-(BOOL)preparePageLayout:(NSPageLayout *)pageLayout {
// do nothing
   return YES;
}

-(BOOL)shouldChangePrintInfo:(NSPrintInfo *)printInfo {
// do nothing
   return YES;
}

-(void)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo delegate:delegate didRunSelector:(SEL)selector contextInfo:(void *)info {
    int button = [[NSPageLayout pageLayout] runModalWithPrintInfo:printInfo];
    if ([delegate respondsToSelector:selector]) {
        // Tell delegate if the print info was updated.
        void (*delegateMethod)(id, SEL, id, BOOL, void *);
        delegateMethod = (void (*)(id, SEL, id, BOOL, void *))[delegate methodForSelector:selector];
        delegateMethod(delegate, selector, self, button == NSOKButton, info);
    }
}

-(void)runModalPrintOperation:(NSPrintOperation *)printOperation delegate:delegate didRunSelector:(SEL)selector contextInfo:(void *)info {
   BOOL success=NO;
   if(printOperation!=nil)
      success=[printOperation runOperation];
   _edenNotifyDocumentDelegate(delegate,selector,self,success,info);
}

-(NSPrintOperation *)printOperationWithSettings:(NSDictionary *)settings error:(NSError **)error {
   NSView *printView=nil;
   for(NSWindowController *controller in _windowControllers){
    NSWindow *window=[controller window];
    if(window!=nil){
     printView=[window contentView];
     if(printView!=nil)
      break;
    }
   }
   if(printView==nil){
    if(error!=NULL)
     *error=[NSError errorWithDomain:NSCocoaErrorDomain
                               code:NSFileNoSuchFileError
                           userInfo:[NSDictionary dictionaryWithObject:@"No window view available for printing"
                                                                forKey:NSLocalizedDescriptionKey]];
    return nil;
   }
   NSPrintInfo *info=[[[self printInfo] copy] autorelease];
   if(settings!=nil)
    [[info dictionary] addEntriesFromDictionary:settings];
   NSPrintOperation *operation=[NSPrintOperation printOperationWithView:printView printInfo:info];
   if(operation==nil && error!=NULL)
    *error=[NSError errorWithDomain:NSCocoaErrorDomain
                              code:NSFileWriteUnknownError
                          userInfo:[NSDictionary dictionaryWithObject:@"Unable to create print operation"
                                                               forKey:NSLocalizedDescriptionKey]];
   return operation;
}

-(void)printDocumentWithSettings:(NSDictionary *)settings showPrintPanel:(BOOL)showPrintPanel delegate:delegate didPrintSelector:(SEL)selector contextInfo:(void *)contextInfo {
   BOOL success=NO;
   if([self _isSelectorOverridden:@selector(printShowingPrintPanel:)]){
    [self printShowingPrintPanel:showPrintPanel];
    success=YES;
   }
   else {
    NSError          *error=nil;
    NSPrintOperation *operation=[self printOperationWithSettings:settings error:&error];

    if(operation==nil){
     _edenNotifyDocumentDelegate(delegate,selector,self,NO,contextInfo);
     return;
    }
    [operation setShowsPrintPanel:showPrintPanel];
    success=[operation runOperation];
   }
   _edenNotifyDocumentDelegate(delegate,selector,self,success,contextInfo);
}

-(void)close {
   int count=[_windowControllers count];

   while(--count>=0)
    [[_windowControllers objectAtIndex:count] close];

   [[NSDocumentController sharedDocumentController] removeDocument:self];
}

-(void)canCloseDocumentWithDelegate:delegate shouldCloseSelector:(SEL)selector contextInfo:(void *)info
{
  BOOL OKToClose;
  if ([self isDocumentEdited])
    {
      NSString * fileName = [self fileName];
      if (fileName == nil)
        fileName = [self displayName];
      int result = NSRunAlertPanel([[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleName"],
                                   NSLocalizedStringFromTableInBundle(@"Save changes to %@?", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                   NSLocalizedStringFromTableInBundle(@"Yes", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                   NSLocalizedStringFromTableInBundle(@"No", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                   NSLocalizedStringFromTableInBundle(@"Cancel", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                                   fileName);
      if (result == NSAlertDefaultReturn)
        {
          [self saveDocumentWithDelegate:delegate
                         didSaveSelector:selector
                             contextInfo:info];
          return;
        }
      else if (result == NSAlertAlternateReturn)
        {
          // Don't save
          OKToClose = YES;
        }
      else
        {
          // Canceled
          OKToClose = NO;
        }
    }
  else
    {
      // No unsaved changes
      OKToClose = YES;
    }

  _edenNotifyDocumentDelegate(delegate, selector, self, OKToClose, info);
}

-(void)shouldCloseWindowController:(NSWindowController *)controller
                          delegate:delegate
               shouldCloseSelector:(SEL)selector
                       contextInfo:(void *)info
{
  if ([controller shouldCloseDocument] || [_windowControllers count] <= 1)
    {
      [self canCloseDocumentWithDelegate:delegate
                     shouldCloseSelector:selector
                             contextInfo:info];
    }
  else
    {
      _edenNotifyDocumentDelegate(delegate, selector, self, YES, info);
    }
}


-(void)revertDocumentToSaved:sender {
   int result=NSRunAlertPanel(nil,
                              NSLocalizedStringFromTableInBundle(@"%@ has been edited. Are you sure you want to undo changes?", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                              NSLocalizedStringFromTableInBundle(@"Revert", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                              NSLocalizedStringFromTableInBundle(@"Cancel", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                              nil,
                              [self displayName]);

   if(result==NSAlertDefaultReturn)
     {
       for (id editor in [[_activeEditors copy] autorelease])
         [editor discardEditing];
       [self revertToSavedFromFile:[self fileName] ofType:[self fileType]];
     }
}

-(void)saveDocument:sender
{
  [self saveDocumentWithDelegate:nil didSaveSelector:NULL contextInfo:NULL];
}

-(void)saveDocumentAs:sender {
   [self runModalSavePanelForSaveOperation:NSSaveAsOperation delegate:nil didSaveSelector:NULL contextInfo:NULL];
}

-(void)saveDocumentTo:sender {
   [self runModalSavePanelForSaveOperation:NSSaveToOperation delegate:nil didSaveSelector:NULL contextInfo:NULL];
}

-(void)printDocument:sender {
   [self printDocumentWithSettings:nil showPrintPanel:YES delegate:nil didPrintSelector:NULL contextInfo:NULL];
}


-(void)runPageLayout:sender {
   [[NSPageLayout pageLayout] runModal];
}

-(BOOL)validateUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item {
   if(sel_isEqual([item action],@selector(revertDocumentToSaved:)))
    return (_fileURL!=nil)?YES:NO;
   if(sel_isEqual([item action],@selector(saveDocument:)))
    return YES;
   if([self respondsToSelector:[item action]])
    return YES;

   return NO;
}

-(void)objectDidBeginEditing:editor
{
  [_activeEditors addObject:editor];

  BOOL edited = [self isDocumentEdited];
  for (NSWindowController * wc in _windowControllers)
    [wc setDocumentEdited:edited];
}

-(void)objectDidEndEditing:editor
{
  [_activeEditors removeObject:editor];

  BOOL edited = [self isDocumentEdited];
  for (NSWindowController * wc in _windowControllers)
    [wc setDocumentEdited:edited];
}

-(BOOL)validateMenuItem:(NSMenuItem *)item {
   if(sel_isEqual([item action],@selector(revertDocumentToSaved:)))
    return (_fileURL!=nil)?YES:NO;
   if(sel_isEqual([item action],@selector(saveDocument:)))
    return YES;
   if([self respondsToSelector:[item action]])
    return YES;

   return NO;
}

-(BOOL)canCloseDocument {
   return YES;
}

-(NSData *)dataRepresentationOfType:(NSString *)type {
   [NSException raise:NSInternalInconsistencyException format:@"-[%@ %s]",[self class],sel_getName(_cmd)];
   return nil;
}

-(NSDictionary *)fileAttributesToWriteToFile:(NSString *)path ofType:(NSString *)type saveOperation:(NSSaveOperationType)operation {
   return [NSDictionary dictionary];
}

-(NSString *)fileName {
   return [_fileURL path];
}

-(NSString *)fileNameFromRunningSavePanelForSaveOperation:(NSSaveOperationType)operation {
   (void)operation;
   NSSavePanel *panel=[NSSavePanel savePanel];
   NSString *extension=[_fileURL pathExtension];
   if([extension length]==0){
      NSArray *extensions=[[NSDocumentController sharedDocumentController] fileExtensionsFromType:[self fileType]];
      if([extensions count]>0)
         extension=[extensions objectAtIndex:0];
   }
   if([extension length]>0)
      [panel setRequiredFileType:extension];
   if([_fileURL path]!=nil){
      [panel setDirectory:[_fileURL path]];
      [panel setNameFieldStringValue:[[_fileURL path] lastPathComponent]];
   }
   if([panel runModal]!=NSFileHandlingPanelOKButton)
      return nil;
   NSString *filename=[panel filename];
   objc_setAssociatedObject(self,&kNSDocumentLastSavePanelTypeKey,
                            [panel requiredFileType],OBJC_ASSOCIATION_COPY_NONATOMIC);
   return filename;
}

-(NSFileWrapper *)fileWrapperRepresentationOfType:(NSString *)type {
   NSData *data=[self dataRepresentationOfType:type];

   if(data==nil)
    return nil;

   return [[[NSFileWrapper alloc] initRegularFileWithContents:data] autorelease];
}

-(id)initWithContentsOfFile:(NSString *)path ofType:(NSString *)type {
   NSURL   *url=[NSURL fileURLWithPath:path];
   NSError *error;

   [self init];

    [self setFileName:path];
    [self setFileType:type];

    error=nil;
   if(![self readFromURL:url ofType:type error:&error]){
       NSRunAlertPanel(nil,
                       NSLocalizedStringFromTableInBundle(@"Can't open file '%@'. Error = %@", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                       NSLocalizedStringFromTableInBundle(@"OK", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                       nil, nil, path, error);
    [self dealloc];
    return nil;
   }
   [self _updateFileModificationDate];

   return self;
}


-(id)initWithContentsOfURL:(NSURL *)url ofType:(NSString *)type {
   NSError  *error;

   [self init];

   error=nil;
    [self setFileURL:url];
    [self setFileType:type];
   if(![self readFromURL:url ofType:type error:&error]){
        NSRunAlertPanel(nil,
                        NSLocalizedStringFromTableInBundle(@"Can't open file '%@'. Error = %@", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                        NSLocalizedStringFromTableInBundle(@"OK", nil, [NSBundle bundleForClass: [NSDocument class]], @""),
                        nil, nil, url, error);
    [self dealloc];
    return nil;
   }
   [self _updateFileModificationDate];

   return self;
}

-(BOOL)loadDataRepresentation:(NSData *)data ofType:(NSString *)type {
   [NSException raise:NSInternalInconsistencyException format:@"-[%@ %s]",[self class],sel_getName(_cmd)];
   return NO;
}

-(BOOL)loadFileWrapperRepresentation:(NSFileWrapper *)fileWrapper ofType:(NSString *)type {

   if([fileWrapper isRegularFile])
    return [self loadDataRepresentation:[fileWrapper regularFileContents] ofType:type];

   return NO;
}

-(void)printShowingPrintPanel:(BOOL)flag {
   // do nothing
   NSPrintOperation *operation=[self printOperationWithSettings:nil error:NULL];
   if(operation==nil)
    return;
   [operation setShowsPrintPanel:flag];
   [operation runOperation];
}

-(BOOL)readFromFile:(NSString *)path ofType:(NSString *)type {
   NSData *data=[[NSData alloc] initWithContentsOfFile:path];

   if(data==nil)
    return NO;

   if(![self loadDataRepresentation:data ofType:type]){
    [data release];
    return NO;
   }

   [data release];
   return YES;
}

-(BOOL)readFromURL:(NSURL *)url ofType:(NSString *)type {
   return [self readFromFile:[url path] ofType:type];
}

-(BOOL)revertToSavedFromFile:(NSString *)path ofType:(NSString *)type {
   if([self readFromFile:path ofType:type]){
    [self updateChangeCount:NSChangeCleared];
    return YES;
   }

   return NO;
}

-(BOOL)revertToSavedFromURL:(NSURL *)url ofType:(NSString *)type {
   if([self readFromURL:url ofType:type]){
    [self updateChangeCount:NSChangeCleared];
    return YES;
   }

   return NO;
}

-(int)runModalSavePanel:(NSSavePanel *)savePanel withAccessoryView:(NSView *)accessoryView {
   if(savePanel==nil)
      return 0;
   if(accessoryView!=nil)
      [savePanel setAccessoryView:accessoryView];
   if([savePanel nameFieldStringValue]==nil && [[self displayName] length]>0)
      [savePanel setNameFieldStringValue:[self displayName]];
   int result=(int)[savePanel runModal];
   if(result==NSFileHandlingPanelOKButton){
      objc_setAssociatedObject(self,&kNSDocumentLastSavePanelTypeKey,
                               [savePanel requiredFileType],OBJC_ASSOCIATION_COPY_NONATOMIC);
      if([[savePanel filename] length]==0)
         objc_setAssociatedObject(self,&kNSDocumentLastSavePanelHiddenKey,[NSNumber numberWithBool:NO],OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   return result;
}

-(NSInteger)runModalPageLayoutWithPrintInfo:(NSPrintInfo *)printInfo {
   return [[NSPageLayout pageLayout] runModalWithPrintInfo:printInfo];
}

-(void)setFileName:(NSString *)path {
   if (path!=nil)
    [self setFileURL:[NSURL fileURLWithPath:path]];
   else
    [self setFileURL:nil];
}

-(void)saveToFile:(NSString *)path saveOperation:(NSSaveOperationType)operation delegate:delegate didSaveSelector:(SEL)selector contextInfo:(void *)context {
   if(path==nil){
    _edenNotifyDocumentDelegate(delegate, selector, self, NO, context);
    return;
   }

   BOOL success=[self writeWithBackupToFile:path ofType:_fileType saveOperation:operation];

   if(success){
    if(operation!=NSSaveToOperation) {
     [self setFileName:path];
    }
     [self updateChangeCount:NSChangeCleared];
   }

   _edenNotifyDocumentDelegate(delegate, selector, self, success, context);
}


-(BOOL)shouldCloseWindowController:(NSWindowController *)controller {
   EdenDocumentCloseResult *result=[[EdenDocumentCloseResult alloc] init];

   // The callback releases its reference when the answer arrives; keep one
   // local reference so a synchronous answer stays valid until we read it.
   [result retain];
   [self shouldCloseWindowController:controller
                            delegate:result
                 shouldCloseSelector:@selector(document:shouldClose:contextInfo:)
                         contextInfo:NULL];
   BOOL received=result->received;
   BOOL shouldClose=result->shouldClose;
   [result release];
   return received ? shouldClose : NO;
}

-(BOOL)writeToFile:(NSString *)path ofType:(NSString *)type {
    NSData *data;

    if ([self _isSelectorOverridden:@selector(dataRepresentationOfType:)])
        data = [self dataRepresentationOfType:type];
    else
        data = [self dataOfType:type error:NULL];

    return [data writeToFile:path atomically:YES];
}

-(BOOL)writeToFile:(NSString *)path ofType:(NSString *)type originalFile:(NSString *)original saveOperation:(NSSaveOperationType)operation {
   if(path==nil)
      return NO;
   if([self keepBackupFile] && original!=nil && [original length]>0 && ![original isEqualToString:path]){
      NSString *backupPath=[original stringByAppendingString:@"~"];
      [[NSFileManager defaultManager] removeItemAtPath:backupPath error:NULL];
      [[NSFileManager defaultManager] copyItemAtPath:original toPath:backupPath error:NULL];
   }
   BOOL success=[self writeToFile:path ofType:type];
   if(success && operation!=NSSaveToOperation){
      NSURL *url=[NSURL fileURLWithPath:path];
      [self setFileURL:url];
      [self setFileType:type];
      [self setFileModificationDate:[NSDate date]];
      [self updateChangeCount:NSChangeCleared];
   }
   return success;
}

-(BOOL)writeToURL:(NSURL *)url ofType:(NSString *)type {
   if(url==nil)
      return NO;
   return [self writeToFile:[url path] ofType:type];
}

-(BOOL)writeWithBackupToFile:(NSString *)path ofType:(NSString *)type saveOperation:(NSSaveOperationType)operation {
   // move original to backup

   if(![self writeToFile:path ofType:type])
    return NO;

   if(![self keepBackupFile]){
    // delete backup
   }
   return YES;
}

-(void)_setUntitledNumber:(int)number {
   _untitledNumber=number;
}



-(void)_undoManagerDidUndoChange:(NSNotification *)note {
    [self updateChangeCount:NSChangeUndone];
}

-(void)_undoManagerDidRedoChange:(NSNotification *)note {
    [self updateChangeCount:NSChangeDone];
}

-(void)_undoManagerDidCloseGroup:(NSNotification *)note {
// FIXME: the following would mark just opened and otherwise pristine documents as changed
//  [self updateChangeCount:NSChangeDone];
   NSUndoManager *undoManager=[note object];
   if([undoManager respondsToSelector:@selector(canUndo)] && [undoManager canUndo] &&
      ![undoManager isUndoing] && ![undoManager isRedoing]){
      [self updateChangeCount:NSChangeDone];
   }
}


#if 0
-(void)windowWillClose:(NSNotification *)note {
   NSWindow *window=[note object];
   int       count=[_windowControllers count];

   while(--count>=0){
    NSWindowController *controller=[_windowControllers objectAtIndex:count];

    if([controller isWindowLoaded] && window==[controller window]){
     BOOL closeMe = [controller shouldCloseDocument];
     [_windowControllers removeObjectAtIndex:count];
     if (closeMe)
      [self close];
     return;
    }
   }
}
#endif

- (void)textDidChange:(NSNotification *)aNotification
{
   [self updateChangeCount:NSChangeDone];
}



- (NSString *)lastComponentOfFileName {
   return _lastComponentOfFileName;
}

- (id)handleSaveScriptCommand:(NSScriptCommand *)command {
   (void)command;
   [self saveDocument:nil];
   return nil;
}

- (id)handleCloseScriptCommand:(NSCloseCommand *)command {
   (void)command;
   [self close];
   return nil;
}

- (id)handlePrintScriptCommand:(NSScriptCommand *)command {
   (void)command;
   [self printDocument:nil];
   return nil;
}

// Fixed objectSpecifier to return nil because NSScriptObjectSpecifier is unavailable in EdenOS.
- (NSScriptObjectSpecifier *)objectSpecifier {
   return nil;
}

@end
