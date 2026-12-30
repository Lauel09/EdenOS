#import <AppKit/NSViewController.h>
#import <AppKit/NSViewController+Storyboard.h>
#import <AppKit/NSView.h>
#import <AppKit/NSControl.h>
#import <AppKit/NSStoryboard.h>
#import <AppKit/NSNibLoading.h>
#import <AppKit/NSNib.h>
#import <AppKit/NSRaise.h>
#import <objc/runtime.h>

static char kVCStoryboardKey;
static char kVCViewLoadedKey;
static char kVCIdentifierKey;

@implementation NSViewController

-(id)init {
   return [self initWithNibName:nil bundle:nil];
}

-(id)initWithNibName:(NSString *)name bundle:(NSBundle *)bundle {
   if((self=[super init])!=nil){
    _nibName=[name copy];
    _nibBundle=[bundle retain];
   }
   return self;
}

-(void)encodeWithCoder:(NSCoder *)coder {
   [super encodeWithCoder:coder];
   NSString *identifier = [self identifier];
   if (identifier != nil && [coder allowsKeyedCoding])
      [coder encodeObject:identifier forKey:@"NSReuseIdentifierKey"];
}

-(id)initWithCoder:(NSCoder *)coder {
   id custom=[NSStoryboard _invokeActiveCreatorWithCoder:coder];
   if(custom!=nil){
    [self release];
    return [custom retain];
   }
   if((self=[super initWithCoder:coder])!=nil){
    if([coder allowsKeyedCoding]){
     NSString *identifier=[coder decodeObjectForKey:@"NSReuseIdentifierKey"];
     if(identifier==nil)
      identifier=[coder decodeObjectForKey:@"NSUserInterfaceItemIdentifier"];
     if(identifier!=nil)
      [self setIdentifier:identifier];
     _nibName=[[coder decodeObjectForKey:@"NSNibName"] copy];
     _title=[[coder decodeObjectForKey:@"NSTitle"] copy];
     NSString *bundleIdentifier=[coder decodeObjectForKey:@"NSNibBundleIdentifier"];
     if(bundleIdentifier!=nil)
      _nibBundle=[[NSBundle bundleWithIdentifier:bundleIdentifier] retain];
     NSView *codedView=[coder decodeObjectForKey:@"NSView"];
     if(codedView!=nil)
      [self setView:codedView];
     NSArray *segues=[coder decodeObjectForKey:@"NSStoryboardSegueTemplates"];
     if(segues==nil)
      segues=[coder decodeObjectForKey:@"UIStoryboardSegueTemplates"];
     if([segues isKindOfClass:[NSArray class]])
      [self _setStoryboardSegueTemplates:segues];
    }
   }

   return self;
}

-(void)dealloc {
   [_nibName release];
   [_nibBundle release];
   [_representedObject release];
   [_title release];
   [_view release];
   [super dealloc];
}

-(NSString *)identifier {
   return objc_getAssociatedObject(self, &kVCIdentifierKey);
}

-(void)setIdentifier:(NSString *)identifier {
   objc_setAssociatedObject(self, &kVCIdentifierKey, identifier,
      OBJC_ASSOCIATION_COPY_NONATOMIC);
}

-(NSString *)nibName {
   return _nibName;
}

-(NSBundle *)nibBundle {
   return _nibBundle;
}

-(NSStoryboard *)storyboard {
   return objc_getAssociatedObject(self, &kVCStoryboardKey);
}

-(void)_setStoryboard:(NSStoryboard *)storyboard {
   objc_setAssociatedObject(self, &kVCStoryboardKey, storyboard, OBJC_ASSOCIATION_ASSIGN);
}

-(BOOL)isViewLoaded {
   return _view!=nil || [objc_getAssociatedObject(self, &kVCViewLoadedKey) boolValue];
}

-(NSView *)viewIfLoaded {
   return _view;
}

-(void)loadViewIfNeeded {
   if(![self isViewLoaded]){
    (void)[self view];
   }
}

-(NSView *)view {
   if(_view==nil){
    [self loadView];
    if(![objc_getAssociatedObject(self, &kVCViewLoadedKey) boolValue]){
     objc_setAssociatedObject(self, &kVCViewLoadedKey, [NSNumber numberWithBool:YES], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
     [self viewDidLoad];
    }
   }

   return _view;
}

-(NSString *)title {
   return _title;
}

-(id)representedObject {
   return _representedObject;
}

-(void)setRepresentedObject:object {
   object=[object retain];
   [_representedObject release];
   _representedObject=object;
}

-(void)setTitle:(NSString *)value {
   value=[value retain];
   [_title release];
   _title=value;
}

-(void)setView:(NSView *)value {
   value=[value retain];
   [_view release];
   _view=value;
}

-(void)loadView {
   if(_view!=nil)
    return;

   NSString *name=[self nibName];
   NSBundle *bundle=[self nibBundle];

   if(name!=nil){
    if(bundle==nil)
     bundle=[NSBundle mainBundle];

    NSString     *path=[bundle pathForResource:name ofType:@"nib"];
    NSDictionary *nameTable=[NSDictionary dictionaryWithObject:self forKey:NSNibOwner];

    if(path!=nil){
     [bundle loadNibFile:path externalNameTable:nameTable withZone:NULL];
    } else {
     NSLog(@"NSViewController unable to find nib named %@, bundle=%@",name,bundle);
    }
   }

   if(_view==nil){
    NSView *defaultView=[[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 480, 320)] autorelease];
    [self setView:defaultView];
   }
}

-(void)viewDidLoad {
}

-(void)viewWillAppear {
}

-(void)viewDidAppear {
}

-(void)viewWillDisappear {
}

-(void)viewDidDisappear {
}

static BOOL NSViewControllerFinishEditing(NSView *view,BOOL discard) {
   if(view==nil)
      return YES;
   BOOL success=YES;
   if([view isKindOfClass:[NSControl class]] && [(NSControl *)view currentEditor]!=nil){
      if(discard)
         [(NSControl *)view abortEditing];
      else {
         [(NSControl *)view validateEditing];
         if([(NSControl *)view currentEditor]!=nil && ![(NSControl *)view abortEditing])
            success=NO;
      }
   }
   for(NSView *subview in [view subviews])
      if(!NSViewControllerFinishEditing(subview,discard))
         success=NO;
   return success;
}

-(void)discardEditing {
   NSViewControllerFinishEditing(_view,YES);
}

-(BOOL)commitEditing {
   return NSViewControllerFinishEditing(_view,NO);
}

-(void)commitEditingWithDelegate:delegate didCommitSelector:(SEL)didCommitSelector contextInfo:(void *)contextInfo {
   BOOL didCommit=[self commitEditing];
   if(delegate!=nil && didCommitSelector!=NULL && [delegate respondsToSelector:didCommitSelector]){
      void (*callback)(id,SEL,BOOL,void *)=(void (*)(id,SEL,BOOL,void *))[delegate methodForSelector:didCommitSelector];
      callback(delegate,didCommitSelector,didCommit,contextInfo);
   }
}

@end
