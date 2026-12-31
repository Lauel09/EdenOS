#import <AppKit/NSResponder.h>
#import <AppKit/NSStoryboard.h>

@class NSView;

@interface NSViewController : NSResponder <NSSeguePerforming> {
    NSString *_nibName;
    NSBundle *_nibBundle;
    id _representedObject;
    NSString *_title;
    NSView *_view;
}

- (id)initWithNibName:(NSString *)name bundle:(NSBundle *)bundle;

- (NSString *)nibName;
- (NSBundle *)nibBundle;
- (NSString *)identifier;
- (void)setIdentifier:(NSString *)identifier;
- (NSStoryboard *)storyboard;
- (void)_setStoryboard:(NSStoryboard *)storyboard;

- (NSView *)view;
- (NSView *)viewIfLoaded;
- (BOOL)isViewLoaded;
- (NSString *)title;
- (id)representedObject;

- (void)setRepresentedObject:object;

- (void)setTitle:(NSString *)value;

- (void)setView:(NSView *)value;

- (void)loadView;
- (void)viewDidLoad;
- (void)viewWillAppear;
- (void)viewDidAppear;
- (void)viewWillDisappear;
- (void)viewDidDisappear;

- (void)discardEditing;

- (BOOL)commitEditing;
- (void)commitEditingWithDelegate:delegate didCommitSelector:(SEL)didCommitSelector contextInfo:(void *)contextInfo;

@end
