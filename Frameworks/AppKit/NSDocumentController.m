/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2009 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSDocumentController.h>
#import <AppKit/NSDocument.h>
#import <AppKit/NSOpenPanel.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindowController.h>
#import <AppKit/NSRaise.h>
#import <AppKit/NSWorkspace.h>
#import <CoreServices/CoreServices.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSTask.h>
#include <limits.h>
#include <stdlib.h>

/* CoreServices.h re-exports LaunchServices; declare the APIs used here that
 * Apple exposes in LaunchServices.h (EdenOS implements them in LSRegistry.c). */
extern CFURLRef LSCopyDefaultApplicationURLForURL(CFURLRef inURL,
                                                  LSRolesMask inRoleMask,
                                                  CFErrorRef *outError);
extern CFArrayRef LSCopyApplicationURLsForURL(CFURLRef inURL,
                                              LSRolesMask inRoleMask);
extern CFArrayRef LSCopyApplicationURLsForBundleIdentifier(
    CFStringRef inBundleIdentifier, CFErrorRef *outError);
extern void LSRecentItemsAddDocument(CFStringRef path);
#define EDEN_WS_ROLES_ALL ((LSRolesMask)0xFFFFFFFFu)

@interface NSDocument(private)
-(void)_setUntitledNumber:(int)number;
@end

@interface NSDocumentController(forward)
-(void)_updateRecentDocumentsMenu;
@end

@interface NSMenu(private)
-(NSMenu *)_menuWithName:(NSString *)name;
@end

static void _edenNotifyDocumentControllerDelegate(id delegate, SEL selector,
                                                  id controller, BOOL result,
                                                  void *info) {
    if (delegate == nil || selector == NULL || ![delegate respondsToSelector:selector])
        return;

    void (*delegateMethod)(id, SEL, id, BOOL, void *) =
        (void (*)(id, SEL, id, BOOL, void *))[delegate methodForSelector:selector];
    delegateMethod(delegate, selector, controller, result, info);
}

@implementation NSDocumentController

static NSDocumentController *shared=nil;

+sharedDocumentController {
   if(shared==nil){
    NSDocumentController *instance = [[self alloc] init];
    [instance release];
    [shared _updateRecentDocumentsMenu];
   }

   return shared;
}

-init {
   if(shared!=nil){
    [self release];
    return [shared retain];
   }

   self=[super init];
   if(self==nil)
    return nil;

   shared=[self retain];
   _documents=[NSMutableArray new];
   _fileTypes=[[[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleDocumentTypes"] retain];
   _autosavingDelay=0;
   return self;
}

-(void)dealloc {
   if(shared==self)
    shared=nil;
   [_documents release];
   [_fileTypes release];
   [super dealloc];
}

-initWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
   return nil;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   NSUnimplementedMethod();
}

-(NSString *)defaultType {
   if([_fileTypes count]==0)
    return nil;

   return [(NSDictionary *)[_fileTypes objectAtIndex:0] objectForKey:@"CFBundleTypeName"];
}

-(NSArray *)documentClassNames {
   NSMutableSet *result=[NSMutableSet set];
   int           i,count=[_fileTypes count];
   
   for(i=0;i<count;i++)
    [result addObject:[(NSDictionary *)[_fileTypes objectAtIndex:i] objectForKey:@"NSDocumentClass"]];
   
   return [result allObjects];
}

-(NSTimeInterval)autosavingDelay {
   return _autosavingDelay;
}

-(NSDictionary *)_infoForType:(NSString *)type {
   int i,count=[_fileTypes count];
   
   for(i=0;i<count;i++){
    NSDictionary *check=[_fileTypes objectAtIndex:i];
    NSString     *name=[check objectForKey:@"CFBundleTypeName"];

    if([name isEqualToString:type])
     return check;
   }
   return nil;
}

-(NSString *)displayNameForType:(NSString *)type {
   NSDictionary *info=[self _infoForType:type];
   NSString     *result=[info objectForKey:@"CFBundleTypeName"];

   return (result==nil)?type:result;
}

-(Class)documentClassForType:(NSString *)type {
   NSDictionary *info=[self _infoForType:type];
   NSString     *result=[info objectForKey:@"NSDocumentClass"];

   return (result==nil)?Nil:NSClassFromString(result);
}

-(NSArray *)fileExtensionsFromType:(NSString *)type {
   NSDictionary *info=[self _infoForType:type];

   return [info objectForKey:@"CFBundleTypeExtensions"];
}

-(NSArray *)_allFileExtensions {
   NSMutableSet *set=[NSMutableSet set];
   int           i,count=[_fileTypes count];

   for(i=0;i<count;i++){
    NSArray *add=[(NSDictionary *)[_fileTypes objectAtIndex:i] objectForKey:@"CFBundleTypeExtensions"];
    [set addObjectsFromArray:add];
   }

   return [set allObjects];
}

-(NSString *)typeFromFileExtension:(NSString *)extension {
   int i,count=[_fileTypes count];
   NSString *wildcardMatch=nil;

   extension=[extension lowercaseString];
   for(i=0;i<count;i++){
    NSDictionary *check=[_fileTypes objectAtIndex:i];
    NSArray      *names=[check objectForKey:@"CFBundleTypeExtensions"];
    int           extCount=[names count];

    while(--extCount>=0){
     NSString *candidate=[[names objectAtIndex:extCount] lowercaseString];
     if([candidate isEqualToString:extension])
      return [check objectForKey:@"CFBundleTypeName"];
     if(wildcardMatch==nil && [candidate isEqualToString:@"*"])
      wildcardMatch=[check objectForKey:@"CFBundleTypeName"];
    }
   }
   return wildcardMatch;
}

-(void)setAutosavingDelay:(NSTimeInterval)value {
   _autosavingDelay=value;
}

-(NSArray *)documents {
   return _documents;
}

-(void)addDocument:(NSDocument *)document {
   [_documents addObject:document];
}

-(void)removeDocument:(NSDocument *)document {
   [_documents removeObjectIdenticalTo:document];
}

-documentForURL:(NSURL *)url {
   int i,count=[_documents count];
   
   for(i=0;i<count;i++){
    NSDocument *document=[_documents objectAtIndex:i];
    NSURL      *check=[document fileURL];
    
    if(check!=nil && [check isEqual:url])
     return document;
   }
   
   return nil;
}

-currentDocument {
   return [[[NSApp mainWindow] windowController] document];
}

-(NSString *)currentDirectory {
   NSDocument *current=[self currentDocument];
   NSURL      *url=[current fileURL];
   
   if(url!=nil && [url isFileURL]){
    NSString *check=[[url path] stringByDeletingLastPathComponent];
    BOOL      isDirectory;
    
    if([[NSFileManager defaultManager] fileExistsAtPath:check isDirectory:&isDirectory])
     if(isDirectory)
      return check;
   }
   
   NSString * lastOpenPanelDirectory = [[NSUserDefaults standardUserDefaults] stringForKey:@"NSNavLastRootDirectory"];
   if(lastOpenPanelDirectory!=nil)
    return lastOpenPanelDirectory;
    
   return NSHomeDirectory();
}

-(BOOL)hasEditedDocuments {
   int count=[_documents count];
   
   for(int i=0;i<count;i++)
    if([[_documents objectAtIndex:i] isDocumentEdited])
     return YES;
     
   return NO;
}

-documentForWindow:(NSWindow *)window {
   return [[window windowController] document];
}

-(NSString *)typeForContentsOfURL:(NSURL *)url error:(NSError **)error {
   if(![url isFileURL])
    return nil;

   NSString *extension=[[url path] pathExtension];
   if(extension!=nil){
    NSString *matched=[self typeFromFileExtension:extension];
    if(matched!=nil)
     return matched;
   }

   int i,count=[_fileTypes count];
   for(i=0;i<count;i++){
    NSDictionary *check=[_fileTypes objectAtIndex:i];
    NSArray *utis=[check objectForKey:@"LSItemContentTypes"];
    for(NSString *uti in utis){
     if([uti isEqualToString:@"public.data"] ||
        [uti isEqualToString:@"public.item"] ||
        [uti isEqualToString:@"public.content"])
      return [check objectForKey:@"CFBundleTypeName"];
    }
   }

   return nil;
}

-makeDocumentWithContentsOfFile:(NSString *)path ofType:(NSString *)type {
   id    result;
   Class class=[self documentClassForType:type];

   result=[[[class alloc] initWithContentsOfFile:path ofType:type] autorelease];

   return result;
}

-makeDocumentWithContentsOfURL:(NSURL *)url ofType:(NSString *)type error:(NSError **)error {
   id    result;
   Class class=[self documentClassForType:type];

   result=[[[class alloc] initWithContentsOfURL:url ofType:type error:error] autorelease];

   return result;
}

-makeDocumentForURL:(NSURL *)url withContentsOfURL:(NSURL *)contentsURL ofType:(NSString *)type error:(NSError **)error {
   id    result;
   Class class=[self documentClassForType:type];

   result=[[[class alloc] initForURL:url withContentsOfURL:contentsURL ofType:type error:error] autorelease];

   return result;
}

-(id)makeUntitledDocumentOfType:(NSString *)type {
   static int nextUntitledNumber=1;
   id    result;
   Class class=[self documentClassForType:type];

   NSError *error;
   result=[[[class alloc] initWithType:type error:&error] autorelease];
   if (result)
    [result _setUntitledNumber:nextUntitledNumber++];
   else
    [self presentError:error];

   return result;
}

-(id)makeUntitledDocumentOfType:(NSString *)type error:(NSError **)outError {
   /* Cocoa documentation says:
        "For backward binary compatibility with Mac OS X v10.3 and earlier,
         the default implementation of this method instead invokes makeUntitledDocumentOfType: if it is overridden."
      Hence we need to check if this class is a subclass that has this method overridden.
   */
   IMP mine=[NSDocumentController instanceMethodForSelector:@selector(makeUntitledDocumentOfType:)];
   IMP theirs=[self methodForSelector:@selector(makeUntitledDocumentOfType:)];   
   if (mine != theirs) {
    return [self makeUntitledDocumentOfType:type];
   }

   static int nextUntitledNumber=1;
   id    result;
   Class class=[self documentClassForType:type];

   NSError *error;
   result=[[[class alloc] initWithType:type error:&error] autorelease];
   if (result)
    [result _setUntitledNumber:nextUntitledNumber++];
   else {
    if (outError) *outError = error;
    else [self presentError:error];
   }

   return result;
}

-openUntitledDocumentOfType:(NSString *)type display:(BOOL)display {
   NSDocument *result=[self makeUntitledDocumentOfType:type error:NULL];

   if(result!=nil)
    [self addDocument:result];

   [result makeWindowControllers];

   if(display)
    [result showWindows];

   return result;
}

-openUntitledDocumentAndDisplay:(BOOL)display error:(NSError **)error {
   NSString   *type=[self defaultType];

   /* Cocoa documentation says:
        "For backward binary compatibility with Mac OS X v10.3 and earlier,
         the default implementation of this method instead invokes openUntitledDocumentOfType:display: if it is overridden."
      Hence we need to check if this class is a subclass that has this method overridden.
   */
   IMP mine=[NSDocumentController instanceMethodForSelector:@selector(openUntitledDocumentOfType:display:)];
   IMP theirs=[self methodForSelector:@selector(openUntitledDocumentOfType:display:)];
   if (mine != theirs) {
    return [self openUntitledDocumentOfType:type display:display];
   }
   
   NSDocument *result=[self makeUntitledDocumentOfType:type error:error];

   if(result!=nil)
    [self addDocument:result];

   [result makeWindowControllers];

   if(display)
    [result showWindows];

   return result;
}

- (NSDocument *)duplicateDocumentWithContentsOfURL:(NSURL *)url
                                           copying:(BOOL)copying
                                       displayName:(NSString *)displayName
                                             error:(NSError **)outError {
   if (url == nil) {
      if (outError) *outError = [NSError errorWithDomain:NSCocoaErrorDomain
                                                   code:NSFileReadUnknownError
                                               userInfo:nil];
      return nil;
   }
   NSError *error = nil;
   NSString *type = [self typeForContentsOfURL:url error:&error];
   Class cls = type ? [self documentClassForType:type] : Nil;
   if (cls == Nil) {
      if (outError) {
         *outError = error ? error : [NSError errorWithDomain:NSCocoaErrorDomain
                                                        code:NSFileReadUnknownError
                                                    userInfo:nil];
      }
      return nil;
   }
   NSDocument *document = nil;
   if (copying) {
      document = [[cls alloc] initWithContentsOfURL:url ofType:type error:&error];
   } else {
      document = [[cls alloc] initForURL:nil withContentsOfURL:url ofType:type error:&error];
      if (document != nil) {
         [document setAutosavedContentsFileURL:url];
      }
   }
   if (document == nil) {
      if (outError) *outError = error;
      return nil;
   }
   if ([displayName length] > 0) {
      [document setLastComponentOfFileName:displayName];
   }
   [self addDocument:document];
   [document makeWindowControllers];
   return [document autorelease];
}

-openDocumentWithContentsOfFile:(NSString *)path display:(BOOL)display {
   NSString   *extension=[path pathExtension];
   NSString   *type=[self typeFromFileExtension:extension];
   NSDocument *result=[self makeDocumentWithContentsOfFile:path ofType:type];

   if(result!=nil)
    [self addDocument:result];

   [result makeWindowControllers];

   if(display)
    [result showWindows];

   [self noteNewRecentDocument:result];

   return result;
}

-openDocumentWithContentsOfURL:(NSURL *)url display:(BOOL)display error:(NSError **)error {
   IMP mine=[NSDocumentController instanceMethodForSelector:@selector(openDocumentWithContentsOfFile:display:)];
   IMP theirs=[self methodForSelector:@selector(openDocumentWithContentsOfFile:display:)];

   if([url isFileURL] && mine!=theirs)
    return [self openDocumentWithContentsOfFile:[url path] display:display];
   else {
    NSDocument *result=[self documentForURL:url];

    if(result==nil){
     NSString *type=[self typeForContentsOfURL:url error:error];
     if(type!=nil)
      result=[self makeDocumentWithContentsOfURL:url ofType:type error:error];

     if(result!=nil){
      [self addDocument:result];
      [result makeWindowControllers];
      [self noteNewRecentDocument:result];
     }
    }
    if(display && result!=nil)
     [result showWindows];

    return result;
   }
}

-(void)openDocumentWithContentsOfURL:(NSURL *)url
                             display:(BOOL)displayDocument
                   completionHandler:(void (^)(NSDocument *document, BOOL documentWasAlreadyOpen, NSError *error))completionHandler {
   if(url==nil){
    if(completionHandler!=nil)
     completionHandler(nil, NO, nil);
    return;
   }

   NSDocument *existing=[self documentForURL:url];
   if(existing!=nil){
    if(displayDocument)
     [existing showWindows];
    if(completionHandler!=nil)
     completionHandler(existing, YES, nil);
    return;
   }

   NSError *error=nil;
   NSString *type=[self typeForContentsOfURL:url error:&error];
   NSDocument *document=nil;
   if(type!=nil)
    document=[self makeDocumentWithContentsOfURL:url ofType:type error:&error];

   if(document!=nil){
    [self addDocument:document];
    [document makeWindowControllers];
    if(displayDocument)
     [document showWindows];
    [self noteNewRecentDocument:document];
   }

   if(completionHandler!=nil)
    completionHandler(document, NO, error);
}

-(BOOL)reopenDocumentForURL:(NSURL *)url withContentsOfURL:(NSURL *)contentsUL error:(NSError **)error {
   NSUnimplementedMethod();
   return 0;
}

-(void)_closeDocumentsStartingWith:(NSDocument *)document 
                       shouldClose:(BOOL)shouldClose 
                   closeAllContext:(NSDictionary *)context
{
  // This is a recursive callback method. Start it by passing in a document of nil.
  if (shouldClose)
    {
      [document close];
      if ([_documents count] > 0)
        {
          [[_documents lastObject] canCloseDocumentWithDelegate:self 
                                            shouldCloseSelector:@selector(_closeDocumentsStartingWith:shouldClose:closeAllContext:)
                                                    contextInfo:context];
          return;
        }
    }
  
  // Inform our closeAllDocuments delegate of the results.
  id delegate = [context objectForKey:@"delegate"];
  SEL selector = NSSelectorFromString([context objectForKey:@"selector"]);
  void * info = [[context objectForKey:@"contextInfo"] pointerValue];
  BOOL didCloseAll = ([_documents count] == 0);
  [context release];
  _edenNotifyDocumentControllerDelegate(delegate, selector, self, didCloseAll, info);
}

-(void)closeAllDocumentsWithDelegate:delegate didCloseAllSelector:(SEL)selector contextInfo:(void *)info 
{
  NSDictionary * closeAllContext = [[NSDictionary alloc] initWithObjectsAndKeys:
                                    delegate, @"delegate",
                                    NSStringFromSelector(selector), @"selector",
                                    [NSValue valueWithPointer:info], @"contextInfo",
                                    nil];
  [self _closeDocumentsStartingWith:nil shouldClose:YES closeAllContext:closeAllContext];
}

-(void)reviewUnsavedDocumentsWithAlertTitle:(NSString *)title cancellable:(BOOL)cancellable delegate:delegate didReviewAllSelector:(SEL)selector info:(void *)info {
   NSUInteger editedCount = 0;
   for (NSDocument *document in _documents)
      if ([document isDocumentEdited])
         editedCount++;

   if (editedCount <= 1)
     {
       [self closeAllDocumentsWithDelegate:delegate
                     didCloseAllSelector:selector
                             contextInfo:info];
       return;
     }

   NSString *alertTitle = title;
   if (alertTitle == nil)
      alertTitle = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleName"];
   NSString *cancelTitle = cancellable ?
      NSLocalizedStringFromTableInBundle(@"Cancel", nil, [NSBundle bundleForClass: [NSDocumentController class]], @"") : nil;
   int result = NSRunAlertPanel(alertTitle,
                                NSLocalizedStringFromTableInBundle(@"You have documents with unsaved changes.", nil, [NSBundle bundleForClass: [NSDocumentController class]], @""),
                                NSLocalizedStringFromTableInBundle(@"Review Changes…", nil, [NSBundle bundleForClass: [NSDocumentController class]], @""),
                                NSLocalizedStringFromTableInBundle(@"Discard Changes", nil, [NSBundle bundleForClass: [NSDocumentController class]], @""),
                                cancelTitle);
   if (result == NSAlertDefaultReturn)
     {
       [self closeAllDocumentsWithDelegate:delegate
                     didCloseAllSelector:selector
                             contextInfo:info];
     }
   else if (result == NSAlertAlternateReturn)
     {
       NSArray *openDocuments = [NSArray arrayWithArray:_documents];
       for (NSDocument *document in openDocuments)
         {
           if ([_documents indexOfObjectIdenticalTo:document] != NSNotFound)
              [document close];
         }
       _edenNotifyDocumentControllerDelegate(delegate, selector, self,
                                             ([_documents count] == 0), info);
     }
   else
     {
       _edenNotifyDocumentControllerDelegate(delegate, selector, self, NO, info);
     }
}

-(NSError *)willPresentError:(NSError *)error {
// do nothing
   return error;
}

-(BOOL)presentError:(NSError *)error {
	return [NSApp presentError:[self willPresentError:error]];
}

-(void)presentError:(NSError *)error modalForWindow:(NSWindow *)window delegate:delegate didPresentSelector:(SEL)selector contextInfo:(void *)info {
	[NSApp presentError:[self willPresentError:error] modalForWindow:window delegate:delegate didPresentSelector:selector contextInfo:info];
}

-(NSInteger)runModalOpenPanel:(NSOpenPanel *)openPanel forTypes:(NSArray *)extensions {
  NSInteger result = [openPanel runModalForDirectory:[self currentDirectory] file:nil types:extensions];
  if (result)
    [[NSUserDefaults standardUserDefaults] setObject:[openPanel directory] 
                                              forKey:@"NSNavLastRootDirectory"];
  return result;
}

-(NSOpenPanel *)_runOpenPanel {
   NSOpenPanel *openPanel=[NSOpenPanel openPanel];

   [openPanel setAllowsMultipleSelection:YES];

   if([self runModalOpenPanel:openPanel forTypes:[self _allFileExtensions]]){
    return openPanel;
   }
    
   return nil;
}

-(NSArray *)fileNamesFromRunningOpenPanel {
   return [[self _runOpenPanel] filenames];
}

-(NSArray *)URLsFromRunningOpenPanel {
   return [[self _runOpenPanel] URLs];
}

-(NSMutableArray *)_recentDocumentPaths {
   NSFileManager  *fileManager = [NSFileManager defaultManager];
   NSMutableArray *paths=[NSMutableArray arrayWithArray:[[NSUserDefaults standardUserDefaults] arrayForKey:@"NSRecentDocumentPaths"]];
   int             i,count=[paths count];

   for (i=count-1;i>=0;i--)
    if (![fileManager fileExistsAtPath:[paths objectAtIndex:i]])
     [paths removeObjectAtIndex:i];

   if ([paths count]!=count)
     [[NSUserDefaults standardUserDefaults] setObject:paths forKey:@"NSRecentDocumentPaths"];

   return paths;
}

-(void)_openRecentDocument:sender {
   NSArray    *paths=[self _recentDocumentPaths];
   NSMenuItem *item=sender;
   int         tag=[item tag];

   if(tag>=0 && tag<[paths count]){
    NSError *error=nil;
    NSURL   *url=[NSURL fileURLWithPath:[paths objectAtIndex:tag]];
    
    if (![self openDocumentWithContentsOfURL:url display:YES error:&error] || error) {
     if ([url isFileURL]) {
      NSObject <NSApplicationDelegate> *appDelegate = [NSApp delegate];
      if ([appDelegate respondsToSelector:@selector(application:openFiles:)]) {
       [appDelegate application:NSApp openFiles:[NSArray arrayWithObject:[url path]]];       
      } else if ([appDelegate respondsToSelector:@selector(application:openFile:)]) {
       [appDelegate application:NSApp openFile:[url path]];       
      }
     }
    }
   }
}

-(void)_removeAllRecentDocumentsFromMenu:(NSMenu *)menu {
   int count=[[menu itemArray] count];

   while(--count>=0){
    NSMenuItem *check=[[menu itemArray] objectAtIndex:count];
    
    if(sel_isEqual([check action],@selector(_openRecentDocument:))){
     [menu removeItemAtIndex:count];
    }
   }
}

-(void)_updateRecentDocumentsMenu {
   NSMenu         *menu=[[NSApp mainMenu] _menuWithName:@"_NSRecentDocumentsMenu"];
   NSArray        *array=[self _recentDocumentPaths];
   int             i,j,count=[array count];
   NSMutableArray *lastPathArray=[[NSMutableArray alloc] init];
 
   [self _removeAllRecentDocumentsFromMenu:menu];
   
   if([[menu itemArray] count]>0){
    if([array count]==0){
     if([[[menu itemArray] objectAtIndex:0] isSeparatorItem])
      [menu removeItemAtIndex:0];
    }
    else {
     if(![[[menu itemArray] objectAtIndex:0] isSeparatorItem])
      [menu insertItem:[NSMenuItem separatorItem] atIndex:0];
    }
   }

   // Shorten entries to the last path component, but not for then-duplicates.
   for(i=0;i<count;i++){
    NSString *lastPath=[(NSString *)[array objectAtIndex:i] lastPathComponent];
    NSInteger occurences=0;

    for(j=0;j<count;j++){
     if([[(NSString *)[array objectAtIndex:j] lastPathComponent] isEqualToString:lastPath])
      occurences++;
    }
    if(occurences>1)
     [lastPathArray addObject:[array objectAtIndex:i]];
    else
     [lastPathArray addObject:lastPath];
   }

   while(--count>=0){
    NSString   *path=[lastPathArray objectAtIndex:count];
    NSMenuItem *item=[[[NSMenuItem alloc] initWithTitle:path action:@selector(_openRecentDocument:) keyEquivalent:nil] autorelease];
    
    [item setTag:count];
    [menu insertItem:item atIndex:0];
   }
   [lastPathArray release];
}

-(NSArray *)recentDocumentURLs {
   NSArray        *paths=[self _recentDocumentPaths];
   int             i,count=[paths count];
   NSMutableArray *result=[NSMutableArray arrayWithCapacity:count];
   
   for(i=0;i<count;i++)
    [result addObject:[NSURL fileURLWithPath:[paths objectAtIndex:i]]];
    
   return result;
}

-(NSUInteger)maximumRecentDocumentCount {
   NSString *value=[[NSUserDefaults standardUserDefaults] stringForKey:@"NSRecentDocumentMaximum"];
   
   return (value==nil)?10:(NSUInteger)[value integerValue];
}

-(void)noteNewRecentDocumentURL:(NSURL *)url {
   NSString       *path=[url path];
   if(path==nil)
      return;
   NSMutableArray *array=[self _recentDocumentPaths];

   [array removeObject:path];
   [array insertObject:path atIndex:0];
   
   while([array count]>[self maximumRecentDocumentCount])
    [array removeLastObject];
    
   [[NSUserDefaults standardUserDefaults] setObject:array forKey:@"NSRecentDocumentPaths"];
   [self _updateRecentDocumentsMenu];
   [NSApp addRecentItem:url];
   LSRecentItemsAddDocument((CFStringRef)path);
}

-(void)noteNewRecentDocument:(NSDocument *)document {
   NSURL *url=[document fileURL];
  
   if(url!=nil)
    [self noteNewRecentDocumentURL:url];
}

-(void)clearRecentDocuments:sender {
   NSArray *array=[NSArray array];
   
   [[NSUserDefaults standardUserDefaults] setObject:array forKey:@"NSRecentDocumentPaths"];
   [self _updateRecentDocumentsMenu];
}

-(void)newDocument:sender {
   [self openUntitledDocumentAndDisplay:YES error:NULL];
}

-(void)openDocument:sender {
   NSArray *files=[self fileNamesFromRunningOpenPanel];
   int      i,count=[files count];

   for(i=0;i<count;i++){
    NSError *error=nil;
    NSURL   *url=[NSURL fileURLWithPath:[files objectAtIndex:i]];

    [self openDocumentWithContentsOfURL:url display:YES error:&error];
   }
}

-(void)saveAllDocuments:sender {
   int i,count=[_documents count];
   
   while(--count>=0){
    NSDocument *document=[_documents objectAtIndex:count];
    
    if([document isDocumentEdited])
     [document saveDocument:sender];
   }
}

static BOOL actionIsDocumentController(SEL selector){
   if(sel_isEqual(selector,@selector(saveAllDocuments:)))
    return YES;
   if(sel_isEqual(selector,@selector(openDocument:)))
    return YES;
   if(sel_isEqual(selector,@selector(newDocument:)))
    return YES;
   if(sel_isEqual(selector,@selector(clearRecentDocuments:)))
    return YES;
   if(sel_isEqual(selector,@selector(_openRecentDocument:)))
    return YES;
   
   return NO;
}

-(BOOL)validateMenuItem:(NSMenuItem *)item {
   return (actionIsDocumentController([item action]) || [self respondsToSelector:[item action]]);
}

-(BOOL)validateUserInterfaceItem:(id <NSValidatedUserInterfaceItem>)item {
   return (actionIsDocumentController([item action]) || [self respondsToSelector:[item action]]);
}

-(BOOL)application:sender openFile:(NSString *)path {
   NSError    *error=nil;
   NSURL      *url=[NSURL fileURLWithPath:path];
   NSDocument *document=[self openDocumentWithContentsOfURL:url display:YES error:&error];

   return (document!=nil)?YES:NO;
}

-(BOOL)closeAllDocuments {
   NSUnimplementedMethod();
   return NO;
}

-(BOOL)reviewUnsavedDocumentsWithAlertTitle:(NSString *)title cancellable:(BOOL)cancellable {
   NSUnimplementedMethod();
   return 0;
}

@end

static NSString *_edenWSMissingContentTypeIdentifier(id contentType) {
   if (contentType == nil)
      return nil;
   if ([contentType isKindOfClass:[NSString class]])
      return (NSString *)contentType;
   if ([contentType respondsToSelector:@selector(identifier)]) {
      id identifier = [contentType performSelector:@selector(identifier)];
      if ([identifier isKindOfClass:[NSString class]])
         return (NSString *)identifier;
   }
   return nil;
}

static NSString *_edenWSMissingExtensionForContentType(NSString *identifier) {
   NSDictionary *extensions = [NSDictionary dictionaryWithObjectsAndKeys:
      @"txt", @"public.plain-text",
      @"txt", @"public.utf8-plain-text",
      @"html", @"public.html",
      @"png", @"public.png",
      @"jpg", @"public.jpeg",
      @"tiff", @"public.tiff",
      @"pdf", @"com.adobe.pdf",
      @"png", @"public.image",
      @"mp3", @"public.audio",
      @"mov", @"public.movie",
      @"mp4", @"public.mpeg-4",
      @"mp3", @"public.mp3",
      @"zip", @"public.zip-archive",
      @"zip", @"public.archive",
      nil];
   return [extensions objectForKey:identifier];
}

@implementation NSWorkspace (EdenMissingWorkspaceMethods)

- (NSArray *)URLsForApplicationsToOpenURL:(NSURL *)url {
   if (url == nil)
      return [NSArray array];
   CFArrayRef applications =
       LSCopyApplicationURLsForURL((CFURLRef)url, EDEN_WS_ROLES_ALL);
   if (applications == NULL)
      return [NSArray array];
   /* CFArray/CFURL are toll-free bridged; transfer the +1 ownership to the
    * autorelease pool as the -Copy return contract requires. */
   return [(NSArray *)applications autorelease];
}

- (NSURL *)URLForApplicationToOpenURL:(NSURL *)url {
   if (url == nil)
      return nil;
   CFURLRef application =
       LSCopyDefaultApplicationURLForURL((CFURLRef)url, EDEN_WS_ROLES_ALL, NULL);
   return application != NULL ? [(NSURL *)application autorelease] : nil;
}

- (NSURL *)URLForApplicationToOpenContentType:(id)contentType {
   NSString *identifier = _edenWSMissingContentTypeIdentifier(contentType);
   if (identifier == nil || [identifier length] == 0)
      return nil;
   CFStringRef handler = LSCopyDefaultRoleHandlerForContentType(
       (CFStringRef)identifier, EDEN_WS_ROLES_ALL);
   if (handler != NULL) {
      CFArrayRef applications =
          LSCopyApplicationURLsForBundleIdentifier(handler, NULL);
      CFRelease(handler);
      if (applications != NULL) {
         NSURL *result = nil;
         if (CFArrayGetCount(applications) > 0)
            result = [(NSURL *)CFRetain(CFArrayGetValueAtIndex(applications, 0))
                autorelease];
         CFRelease(applications);
         if (result != nil)
            return result;
      }
   }
   NSString *extension = _edenWSMissingExtensionForContentType(identifier);
   if (extension == nil || [extension length] == 0)
      return nil;
   NSURL *probe = [NSURL fileURLWithPath:
       [@"/.eden-content-type-probe." stringByAppendingString:extension]];
   return [self URLForApplicationToOpenURL:probe];
}

- (NSImage *)iconForContentType:(id)contentType {
   NSString *identifier = _edenWSMissingContentTypeIdentifier(contentType);
   return [self iconForFileType:identifier];
}

- (void)activateFileViewerSelectingURLs:(NSArray *)urls {
   if ([urls count] == 0)
      return;
   NSMutableArray *arguments = [NSMutableArray array];
   for (id item in urls) {
      if (![item isKindOfClass:[NSURL class]])
         continue;
      NSString *path = [(NSURL *)item path];
      if (path == nil || [path length] == 0)
         continue;
      [arguments addObject:@"-R"];
      [arguments addObject:path];
   }
   if ([arguments count] == 0)
      return;
   NSTask *task = [[[NSTask alloc] init] autorelease];
   [task setLaunchPath:@"/usr/bin/open"];
   [task setArguments:arguments];
   @try {
      [task launch];
   } @catch (id exception) {
      (void)exception;
   }
}

@end
