/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSWindowController.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSStoryboard.h>
#import <AppKit/NSNibLoading.h>
#import <AppKit/NSDocument.h>
#import <AppKit/NSNib.h>
#import <AppKit/NSApplication.h>
#import <objc/runtime.h>

@interface NSObject (NSWCStoryboardSegueTemplateDispatch)
- (NSString *)identifier;
- (void)_performWithSource:(id)source sender:(id)sender;
@end

static char kWCContentViewControllerKey;
static char kWCStoryboardKey;
static char kWCSegueTemplatesKey;
static char kWCRetainedSelfKey;

@implementation NSWindowController

-(id)initWithWindow:(NSWindow *)window {
   _nibName=nil;
   _nibPath=nil;
   _owner=self;
   _document=nil;
   _shouldCloseDocument=NO;
   _shouldCascadeWindows=YES;
   _windowFrameAutosaveName=nil;
   [self setWindow:window];
   return self;
}

-(id)initWithWindowNibName:(NSString *)nibName {
   return [self initWithWindowNibName:nibName owner:self];
}

-(id)initWithWindowNibName:(NSString *)nibName owner:owner {
   [self initWithWindow:nil];
   _nibName=[nibName copy];
   _nibPath=nil;
   _owner=owner;
   return self;
}

-(id)initWithWindowNibPath:(NSString *)nibPath owner:owner {
   [self initWithWindow:nil];
   _nibName=[[[nibPath lastPathComponent] stringByDeletingPathExtension] copy];
   _nibPath=[nibPath copy];
   _owner=owner;
   return self;
}

-(id)init {
   return [self initWithWindow:nil];
}

-(id)initWithCoder:(NSCoder *)coder {
   id custom=[NSStoryboard _invokeActiveCreatorWithCoder:coder];
   if(custom!=nil){
    [self release];
    return [custom retain];
   }
   self=[self initWithWindow:nil];
   if(self!=nil && [coder allowsKeyedCoding]){
    NSWindow *codedWindow=[coder decodeObjectForKey:@"NSWindow"];
    if(codedWindow==nil)
     codedWindow=[coder decodeObjectForKey:@"IBWindowTemplate"];
    if(codedWindow!=nil)
     [self setWindow:codedWindow];
    NSViewController *contentVC=[coder decodeObjectForKey:@"IBWindowTemplateContentViewController"];
    if(contentVC!=nil)
     [self setContentViewController:contentVC];
    NSString *nibName=[coder decodeObjectForKey:@"NSWindowNibName"];
    if(nibName!=nil)
     _nibName=[nibName copy];
    NSArray *segues=[coder decodeObjectForKey:@"NSStoryboardSegueTemplates"];
    if(segues==nil)
     segues=[coder decodeObjectForKey:@"UIStoryboardSegueTemplates"];
    if([segues isKindOfClass:[NSArray class]])
     [self _setStoryboardSegueTemplates:segues];
   }
   return self;
}

-(void)dealloc {
   [[NSNotificationCenter defaultCenter] removeObserver:self];
   if(_window != nil){
    if([_window delegate] == self)
     [_window setDelegate:nil];
    if([_window windowController] == self)
     [_window setWindowController:nil];
    if([_window nextResponder] == self)
     [_window setNextResponder:nil];
    [_window release];
    _window=nil;
   }
   [_nibName release];
   [_nibPath release];
   [_windowFrameAutosaveName release];
   [_topLevelObjects makeObjectsPerformSelector:@selector(release)];
   [_topLevelObjects release];
   [super dealloc];
}

-(NSWindow *)window {
   if(_window==nil && [self windowNibPath]!=nil){
    [[self retain] autorelease];
    [self windowWillLoad];
    [_document windowControllerWillLoadNib:self];
    [self loadWindow];
    [self windowDidLoad];
    [_document windowControllerDidLoadNib:self];
   }
   return _window;
}

-(void)_edenSetRetainedSelf:(BOOL)retained {
   if(retained)
    objc_setAssociatedObject(self, &kWCRetainedSelfKey, self, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   else
    objc_setAssociatedObject(self, &kWCRetainedSelfKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)setWindow:(NSWindow *)window {
   if(_window == window)
    return;

   NSWindow *oldWindow=_window;
   if(oldWindow != nil){
    if([oldWindow windowController] == self)
     [oldWindow setWindowController:nil];
    if([oldWindow nextResponder] == self)
     [oldWindow setNextResponder:nil];
   }

   _window=[window retain];
   [oldWindow release];

   if(_window != nil){
    [_window setWindowController:self];
    if([self contentViewController] != nil){
     if([_window contentViewController] == nil)
      [_window setContentViewController:[self contentViewController]];
    }
    [_window setNextResponder:self];
    [_window setReleasedWhenClosed:NO];
    if(_windowFrameAutosaveName != nil && [_windowFrameAutosaveName length] != 0)
     [_window setFrameAutosaveName:_windowFrameAutosaveName];
    [self _edenSetRetainedSelf:YES];
   } else {
    [self _edenSetRetainedSelf:NO];
   }
}

-(NSViewController *)contentViewController {
   NSViewController *vc=objc_getAssociatedObject(self, &kWCContentViewControllerKey);
   if(vc==nil && _window!=nil)
    vc=[_window contentViewController];
   return vc;
}

-(void)setContentViewController:(NSViewController *)viewController {
   objc_setAssociatedObject(self, &kWCContentViewControllerKey, viewController, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   if(viewController!=nil){
    NSWindow *w=[self window];
    if(w==nil){
     w=[[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, 480, 320)
                                   styleMask:(NSTitledWindowMask|NSClosableWindowMask|NSMiniaturizableWindowMask|NSResizableWindowMask)
                                     backing:NSBackingStoreBuffered
                                       defer:NO];
     [self setWindow:w];
     [w release];
    }
    [w setContentViewController:viewController];
   }
}

-(NSStoryboard *)storyboard {
   return objc_getAssociatedObject(self, &kWCStoryboardKey);
}

-(void)_setStoryboard:(NSStoryboard *)storyboard {
   objc_setAssociatedObject(self, &kWCStoryboardKey, storyboard, OBJC_ASSOCIATION_ASSIGN);
}

-(void)_windowDidClose {
   // Fixed _windowDidClose to forward to _edenWindowDidClose because NSWindow notifies its controller using that selector when the window closes.
   [self _edenWindowDidClose];
}

-(void)_edenWindowDidClose {
   [[self retain] autorelease];
   NSDocument *doc=_document;
   if(doc != nil){
    if(_window != nil){
     if([_window delegate] == doc)
      [_window setDelegate:nil];
    }
    [self setWindow:nil];
    [doc removeWindowController:self];
    if([self shouldCloseDocument] || [[doc windowControllers] count] == 0)
     [doc close];
   } else {
    [self setWindow:nil];
   }
   objc_setAssociatedObject(self, &kWCRetainedSelfKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(BOOL)isWindowLoaded {
   return (_window!=nil)?YES:NO;
}

-(void)loadWindow {
   if(![self isWindowLoaded]){
    static       NSPoint cascadeTopLeftSavedPoint={0.0, 0.0};
    NSString     *path=[self windowNibPath];
    NSDictionary *nameTable;
   
    _topLevelObjects = [[NSMutableArray alloc] init];
    nameTable=[NSDictionary dictionaryWithObjectsAndKeys:_owner, NSNibOwner, _topLevelObjects, NSNibTopLevelObjects, nil];

    if(![NSBundle loadNibFile:path externalNameTable:nameTable withZone:NULL]){
     NSLog(@"%s: unable to load nib from file '%@'", __PRETTY_FUNCTION__, path);
    }

    [self synchronizeWindowTitleWithDocumentName];
   
    if (_shouldCascadeWindows)
       cascadeTopLeftSavedPoint=[_window cascadeTopLeftFromPoint:cascadeTopLeftSavedPoint];
   }
}

-(void)windowWillLoad {
  // do nothing
}

-(void)windowDidLoad {
  // do nothing
}

-(void)showWindow:sender {
   [[self window] makeKeyAndOrderFront:sender];
}

-(void)setDocument:(NSDocument *)document {
   _document=document;
}

-(id)document {
   return _document;
}

-(void)setDocumentEdited:(BOOL)flag {
   [_window setDocumentEdited:flag];
}

-(void)close {
   if(_window != nil)
    [_window close];
   else
    [self _edenWindowDidClose];
}

-(BOOL)shouldCloseDocument {
   return _shouldCloseDocument;
}

-(void)setShouldCloseDocument:(BOOL)flag {
   _shouldCloseDocument=flag;
}

-(id)owner {
   return _owner;
}

-(NSString *)windowNibName {
   return _nibName;
}

-(NSString *)windowNibPath {
   if(_nibPath!=nil)
    return _nibPath;
   else {
    NSString *name=[self windowNibName];
    NSBundle *bundle=[NSBundle bundleForClass:[_owner class]];
    NSString *path=[bundle pathForResource:name ofType:@"nib"];

    if(path==nil)
     path=[[NSBundle mainBundle] pathForResource:name ofType:@"nib"];

    return path;
   }
}

-(void)setShouldCascadeWindows:(BOOL)flag {
   _shouldCascadeWindows=flag;
}

-(BOOL)shouldCascadeWindows {
   return _shouldCascadeWindows;
}

-(void)setWindowFrameAutosaveName:(NSString *)name {
   name=[name copy];
   [_windowFrameAutosaveName release];
   _windowFrameAutosaveName=name;
}

-(NSString *)windowFrameAutosaveName {
   return _windowFrameAutosaveName;
}

-(void)synchronizeWindowTitleWithDocumentName {
   if(_document!=nil && _window!=nil){
    NSString *displayName=[_document displayName];
    NSString *title=[self windowTitleForDocumentDisplayName:displayName];

    [_window setTitle:title];
   }
}

-(NSString *)windowTitleForDocumentDisplayName:(NSString *)displayName {
  NSString *appName = [[[NSBundle mainBundle] infoDictionary] objectForKey:@"CFBundleName"]; 
  if (appName)
    return [NSString stringWithFormat:@"%@ - %@", displayName, appName];
  else
    return displayName;
}

-(IBAction)dismissController:(id)sender {
   (void)sender;
   [self close];
}

-(NSArray *)_storyboardSegueTemplates {
   NSMutableArray *arr = objc_getAssociatedObject(self, &kWCSegueTemplatesKey);
   return arr ? [NSArray arrayWithArray:arr] : [NSArray array];
}

-(void)_setStoryboardSegueTemplates:(NSArray *)templates {
   NSMutableArray *arr = templates ? [NSMutableArray arrayWithArray:templates] : [NSMutableArray array];
   objc_setAssociatedObject(self, &kWCSegueTemplatesKey, arr, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

-(void)_addStoryboardSegueTemplate:(id)segueTemplate {
   if (!segueTemplate) return;
   NSMutableArray *arr = objc_getAssociatedObject(self, &kWCSegueTemplatesKey);
   if (!arr) {
    arr = [NSMutableArray array];
    objc_setAssociatedObject(self, &kWCSegueTemplatesKey, arr, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
   }
   if ([arr indexOfObjectIdenticalTo:segueTemplate] == NSNotFound)
    [arr addObject:segueTemplate];
}

-(BOOL)shouldPerformSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender {
   (void)identifier;
   (void)sender;
   return YES;
}

-(void)prepareForSegue:(NSStoryboardSegue *)segue sender:(id)sender {
   (void)segue;
   (void)sender;
}

-(void)performSegueWithIdentifier:(NSStoryboardSegueIdentifier)identifier sender:(id)sender {
   if (!identifier || [identifier length] == 0)
    return;
   NSArray *templates = [self _storyboardSegueTemplates];
   id matched = nil;
   for (id tmpl in templates) {
    if ([tmpl respondsToSelector:@selector(identifier)] &&
        [[tmpl identifier] isEqualToString:identifier]) {
     matched = tmpl;
     break;
    }
   }
   if (!matched)
    return;
   if (![self shouldPerformSegueWithIdentifier:identifier sender:sender])
    return;
   [matched _performWithSource:self sender:sender];
}

@end
