/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStoryboard.m -- Clean-room AppKit NSStoryboard & NSStoryboardSegue.
 *
 * Loads compiled .storyboardc bundles (Info.plist + NIBArchive/keyed .nib
 * scenes), supports NSWindowControllerIdentifiersToNibNames &
 * NSViewControllerIdentifiersToNibNames, macOS 10.15+ creator: blocks,
 * all macOS segue templates (show, modal, sheet, popover, custom, and
 * window/splitView/tabView relationship segues), and NSSeguePerforming.
 */

#import <AppKit/NSStoryboard.h>
#import <AppKit/NSNib.h>
#import <AppKit/NSWindowController.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSViewController+Storyboard.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSView.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSPopover.h>
#import <AppKit/NSTabViewItem.h>
#import <AppKit/NSApplication.h>
#import <objc/runtime.h>

@interface NSViewController (NSStoryboardPrivate)
- (void)_setStoryboard:(NSStoryboard *)storyboard;
- (void)addChildViewController:(NSViewController *)childViewController;
@end

@interface NSWindowController (NSStoryboardPrivate)
- (void)_setStoryboard:(NSStoryboard *)storyboard;
- (void)setContentViewController:(NSViewController *)vc;
@end

@interface NSObject (NSStoryboardRelationshipContainer)
+ (id)splitViewItemWithViewController:(NSViewController *)vc;
- (void)addSplitViewItem:(id)item;
+ (id)tabViewItemWithViewController:(NSViewController *)vc;
- (void)addTabViewItem:(id)item;
- (void)setViewController:(NSViewController *)vc;
@end

/* ========================================================================= */
/* Thread-local creator: block stack                                         */
/* ========================================================================= */

@interface _NSStoryboardCreatorFrame : NSObject {
@public
    NSStoryboardControllerCreator _block;
    BOOL _consumed;
    BOOL _inCreator;
}
@end

@implementation _NSStoryboardCreatorFrame
- (void)dealloc {
    [_block release];
    [super dealloc];
}
@end

static NSString *const kNSStoryboardCreatorStackKey = @"_NSStoryboardCreatorStackKey";

static NSMutableArray *_creatorStack(BOOL create) {
    NSMutableDictionary *td = [[NSThread currentThread] threadDictionary];
    NSMutableArray *stack = [td objectForKey:kNSStoryboardCreatorStackKey];
    if (!stack && create) {
        stack = [NSMutableArray array];
        [td setObject:stack forKey:kNSStoryboardCreatorStackKey];
    }
    return stack;
}

static void _pushCreatorFrame(NSStoryboardControllerCreator block) {
    _NSStoryboardCreatorFrame *frame = [[[_NSStoryboardCreatorFrame alloc] init] autorelease];
    frame->_block = [block copy];
    frame->_consumed = NO;
    frame->_inCreator = NO;
    [_creatorStack(YES) addObject:frame];
}

static void _popCreatorFrame(void) {
    NSMutableArray *stack = _creatorStack(NO);
    if ([stack count] > 0) {
        [stack removeLastObject];
    }
}

/* ========================================================================= */
/* Decodable segue template classes stored inside compiled .storyboardc nibs */
/* ========================================================================= */

APPKIT_EXPORT
@interface NSStoryboardSegueTemplate : NSObject <NSCoding> {
@public
    NSString *_identifier;
    NSString *_segueClassName;
    NSString *_destinationControllerIdentifier;
    id _controller;
    BOOL _performOnViewLoad;
    NSStoryboard *_storyboard; /* assign */
}
- (NSString *)identifier;
- (NSString *)segueClassName;
- (NSString *)destinationControllerIdentifier;
- (id)controller;
- (void)setController:(id)controller;
- (BOOL)performOnViewLoad;
- (NSStoryboard *)storyboard;
- (void)setStoryboard:(NSStoryboard *)storyboard;
- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender;
- (void)_performWithSource:(id)source sender:(id)sender;
@end

@implementation NSStoryboardSegueTemplate

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self && [coder allowsKeyedCoding]) {
        _identifier = [[coder decodeObjectForKey:@"NSIdentifier"] copy];
        if (!_identifier) {
            _identifier = [[coder decodeObjectForKey:@"UIIdentifier"] copy];
        }
        _segueClassName = [[coder decodeObjectForKey:@"NSSegueClassName"] copy];
        if (!_segueClassName) {
            _segueClassName = [[coder decodeObjectForKey:@"NSCustomSegueClassName"] copy];
        }
        _destinationControllerIdentifier =
            [[coder decodeObjectForKey:@"NSDestinationControllerIdentifier"] copy];
        if (!_destinationControllerIdentifier) {
            _destinationControllerIdentifier =
                [[coder decodeObjectForKey:@"UIDestinationViewControllerIdentifier"] copy];
        }
        _controller = [coder decodeObjectForKey:@"NSController"];
        _performOnViewLoad = [coder decodeBoolForKey:@"NSPerformOnViewLoad"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_identifier) [coder encodeObject:_identifier forKey:@"NSIdentifier"];
        if (_segueClassName) [coder encodeObject:_segueClassName forKey:@"NSSegueClassName"];
        if (_destinationControllerIdentifier) {
            [coder encodeObject:_destinationControllerIdentifier
                         forKey:@"NSDestinationControllerIdentifier"];
        }
        if (_controller) [coder encodeConditionalObject:_controller forKey:@"NSController"];
        if (_performOnViewLoad) [coder encodeBool:YES forKey:@"NSPerformOnViewLoad"];
    }
}

- (void)dealloc {
    [_identifier release];
    [_segueClassName release];
    [_destinationControllerIdentifier release];
    [super dealloc];
}

- (NSString *)identifier { return _identifier; }
- (NSString *)segueClassName { return _segueClassName; }
- (NSString *)destinationControllerIdentifier { return _destinationControllerIdentifier; }
- (id)controller { return _controller; }
- (void)setController:(id)controller { _controller = controller; }
- (BOOL)performOnViewLoad { return _performOnViewLoad; }
- (NSStoryboard *)storyboard { return _storyboard; }
- (void)setStoryboard:(NSStoryboard *)storyboard { _storyboard = storyboard; }

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    (void)sender;
    if (_segueClassName && [_segueClassName length] > 0) {
        Class cls = NSClassFromString(_segueClassName);
        if (cls && [cls isSubclassOfClass:[NSStoryboardSegue class]]) {
            return [[[cls alloc] initWithIdentifier:_identifier
                                             source:source
                                        destination:destination] autorelease];
        }
    }
    return [[[NSStoryboardSegue alloc] initWithIdentifier:_identifier
                                                   source:source
                                              destination:destination] autorelease];
}

- (void)_performWithSource:(id)source sender:(id)sender {
    id src = source ?: _controller;
    NSStoryboard *sb = _storyboard;
    if (!sb && [src respondsToSelector:@selector(storyboard)]) {
        sb = [src storyboard];
    }
    if (!sb || !_destinationControllerIdentifier) return;
    id dest = [sb instantiateControllerWithIdentifier:_destinationControllerIdentifier];
    if (!dest) return;
    NSStoryboardSegue *segue = [self _segueWithSource:src destination:dest sender:sender];
    if (!segue) return;
    if ([src respondsToSelector:@selector(prepareForSegue:sender:)]) {
        [src prepareForSegue:segue sender:sender];
    }
    [segue perform];
}

@end

APPKIT_EXPORT
@interface NSStoryboardRelationshipSegueTemplate : NSStoryboardSegueTemplate {
@public
    NSString *_relationshipName;
}
- (NSString *)relationshipName;
@end

@implementation NSStoryboardRelationshipSegueTemplate

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self && [coder allowsKeyedCoding]) {
        _relationshipName = [[coder decodeObjectForKey:@"NSRelationshipName"] copy];
        if (!_relationshipName) {
            _relationshipName = [[coder decodeObjectForKey:@"NSRelationship"] copy];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding] && _relationshipName) {
        [coder encodeObject:_relationshipName forKey:@"NSRelationshipName"];
    }
}

- (void)dealloc {
    [_relationshipName release];
    [super dealloc];
}

- (NSString *)relationshipName { return _relationshipName; }

+ (void)_applyRelationship:(NSString *)relName source:(id)source destination:(id)dest {
    if (!source || !dest) return;

    /* 1. NSWindowController -> contentViewController */
    if ([source isKindOfClass:[NSWindowController class]] &&
        [dest isKindOfClass:[NSViewController class]] &&
        (!relName ||
         [relName rangeOfString:@"contentViewController" options:NSCaseInsensitiveSearch].location != NSNotFound ||
         [relName rangeOfString:@"window content" options:NSCaseInsensitiveSearch].location != NSNotFound)) {
        [(NSWindowController *)source setContentViewController:(NSViewController *)dest];
        return;
    }

    /* 2. NSSplitViewController -> splitViewItems */
    BOOL isSplitRel =
        (relName && [relName rangeOfString:@"split" options:NSCaseInsensitiveSearch].location != NSNotFound) ||
        [source respondsToSelector:@selector(addSplitViewItem:)];
    if (isSplitRel && [dest isKindOfClass:[NSViewController class]]) {
        if ([source respondsToSelector:@selector(addSplitViewItem:)]) {
            Class itemCls = NSClassFromString(@"NSSplitViewItem");
            id splitItem = nil;
            if (itemCls && [itemCls respondsToSelector:@selector(splitViewItemWithViewController:)]) {
                splitItem = [itemCls splitViewItemWithViewController:(NSViewController *)dest];
            }
            if (splitItem) {
                [source addSplitViewItem:splitItem];
                return;
            }
        }
        if ([source respondsToSelector:@selector(addChildViewController:)]) {
            [source addChildViewController:(NSViewController *)dest];
            return;
        }
    }

    /* 3. NSTabViewController -> tabViewItems */
    BOOL isTabRel =
        (relName && [relName rangeOfString:@"tab" options:NSCaseInsensitiveSearch].location != NSNotFound) ||
        [source respondsToSelector:@selector(addTabViewItem:)];
    if (isTabRel && [dest isKindOfClass:[NSViewController class]]) {
        if ([source respondsToSelector:@selector(addTabViewItem:)]) {
            id tabItem = nil;
            if ([NSTabViewItem respondsToSelector:@selector(tabViewItemWithViewController:)]) {
                tabItem = [NSTabViewItem tabViewItemWithViewController:(NSViewController *)dest];
            } else {
                NSTabViewItem *ti = [[[NSTabViewItem alloc]
                    initWithIdentifier:[(NSViewController *)dest title] ?: @"tab"] autorelease];
                if ([(NSViewController *)dest title]) {
                    [ti setLabel:[(NSViewController *)dest title]];
                }
                [ti setView:[(NSViewController *)dest view]];
                tabItem = ti;
            }
            if (tabItem) {
                [source addTabViewItem:tabItem];
                return;
            }
        }
        if ([source respondsToSelector:@selector(addChildViewController:)]) {
            [source addChildViewController:(NSViewController *)dest];
            return;
        }
    }

    /* 4. Generic child view controller relationship */
    if ([source isKindOfClass:[NSViewController class]] &&
        [dest isKindOfClass:[NSViewController class]] &&
        [source respondsToSelector:@selector(addChildViewController:)]) {
        [source addChildViewController:(NSViewController *)dest];
    }
}

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    (void)sender;
    NSString *rel = [[_relationshipName copy] autorelease];
    return [NSStoryboardSegue segueWithIdentifier:_identifier
                                           source:source
                                      destination:destination
                                   performHandler:^{
        [NSStoryboardRelationshipSegueTemplate _applyRelationship:rel
                                                           source:source
                                                      destination:destination];
    }];
}

@end

APPKIT_EXPORT
@interface NSStoryboardShowSegueTemplate : NSStoryboardSegueTemplate {
@public
    NSString *_uniqueControllerIdentifier;
}
@end

@implementation NSStoryboardShowSegueTemplate

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self && [coder allowsKeyedCoding]) {
        _uniqueControllerIdentifier = [[coder decodeObjectForKey:@"NSUniqueControllerIdentifier"] copy];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding] && _uniqueControllerIdentifier) {
        [coder encodeObject:_uniqueControllerIdentifier forKey:@"NSUniqueControllerIdentifier"];
    }
}

- (void)dealloc {
    [_uniqueControllerIdentifier release];
    [super dealloc];
}

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    (void)sender;
    return [NSStoryboardSegue segueWithIdentifier:_identifier
                                           source:source
                                      destination:destination
                                   performHandler:^{
        if ([destination isKindOfClass:[NSWindowController class]]) {
            [(NSWindowController *)destination showWindow:source];
        } else if ([destination isKindOfClass:[NSViewController class]]) {
            if ([source isKindOfClass:[NSWindowController class]]) {
                [(NSWindowController *)source setContentViewController:(NSViewController *)destination];
                [(NSWindowController *)source showWindow:source];
            } else {
                NSWindow *win = [NSWindow windowWithContentViewController:(NSViewController *)destination];
                [win makeKeyAndOrderFront:source];
            }
        }
    }];
}

@end

APPKIT_EXPORT
@interface NSStoryboardModalSegueTemplate : NSStoryboardSegueTemplate
@end

@implementation NSStoryboardModalSegueTemplate

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    (void)sender;
    return [NSStoryboardSegue segueWithIdentifier:_identifier
                                           source:source
                                      destination:destination
                                   performHandler:^{
        if ([source isKindOfClass:[NSViewController class]] &&
            [destination isKindOfClass:[NSViewController class]]) {
            [(NSViewController *)source presentViewControllerAsModalWindow:(NSViewController *)destination];
        } else if ([source isKindOfClass:[NSWindowController class]] &&
                   [destination isKindOfClass:[NSViewController class]]) {
            NSViewController *contentVC = [(NSWindowController *)source contentViewController];
            if (contentVC) {
                [contentVC presentViewControllerAsModalWindow:(NSViewController *)destination];
            } else {
                NSWindow *win = [NSWindow windowWithContentViewController:(NSViewController *)destination];
                [win makeKeyAndOrderFront:source];
            }
        } else if ([destination isKindOfClass:[NSWindowController class]]) {
            [(NSWindowController *)destination showWindow:source];
        }
    }];
}

@end

APPKIT_EXPORT
@interface NSStoryboardSheetSegueTemplate : NSStoryboardSegueTemplate
@end

@implementation NSStoryboardSheetSegueTemplate

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    (void)sender;
    return [NSStoryboardSegue segueWithIdentifier:_identifier
                                           source:source
                                      destination:destination
                                   performHandler:^{
        if ([source isKindOfClass:[NSViewController class]] &&
            [destination isKindOfClass:[NSViewController class]]) {
            [(NSViewController *)source presentViewControllerAsSheet:(NSViewController *)destination];
        } else if ([source isKindOfClass:[NSWindowController class]] &&
                   [destination isKindOfClass:[NSViewController class]]) {
            NSViewController *contentVC = [(NSWindowController *)source contentViewController];
            if (contentVC) {
                [contentVC presentViewControllerAsSheet:(NSViewController *)destination];
            }
        }
    }];
}

@end

APPKIT_EXPORT
@interface NSStoryboardPopoverSegueTemplate : NSStoryboardSegueTemplate {
@public
    NSView *_anchorView;
    NSPopoverBehavior _popoverBehavior;
    NSRectEdge _preferredEdge;
}
@end

@implementation NSStoryboardPopoverSegueTemplate

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self) {
        _popoverBehavior = NSPopoverBehaviorTransient;
        _preferredEdge = NSMaxYEdge;
        if ([coder allowsKeyedCoding]) {
            _anchorView = [[coder decodeObjectForKey:@"NSAnchorView"] retain];
            if ([coder containsValueForKey:@"NSPopoverBehavior"]) {
                _popoverBehavior = (NSPopoverBehavior)[coder decodeIntegerForKey:@"NSPopoverBehavior"];
            }
            if ([coder containsValueForKey:@"NSPreferredEdge"]) {
                _preferredEdge = (NSRectEdge)[coder decodeIntegerForKey:@"NSPreferredEdge"];
            }
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        if (_anchorView) [coder encodeConditionalObject:_anchorView forKey:@"NSAnchorView"];
        [coder encodeInteger:_popoverBehavior forKey:@"NSPopoverBehavior"];
        [coder encodeInteger:(NSInteger)_preferredEdge forKey:@"NSPreferredEdge"];
    }
}

- (void)dealloc {
    [_anchorView release];
    [super dealloc];
}

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    NSView *anchor = _anchorView;
    NSPopoverBehavior behavior = _popoverBehavior;
    NSRectEdge edge = _preferredEdge;
    return [NSStoryboardSegue segueWithIdentifier:_identifier
                                           source:source
                                      destination:destination
                                   performHandler:^{
        NSViewController *srcVC = nil;
        if ([source isKindOfClass:[NSViewController class]]) {
            srcVC = (NSViewController *)source;
        } else if ([source isKindOfClass:[NSWindowController class]]) {
            srcVC = [(NSWindowController *)source contentViewController];
        }
        if (srcVC && [destination isKindOfClass:[NSViewController class]]) {
            NSView *posView = anchor;
            if (!posView && [sender isKindOfClass:[NSView class]]) {
                posView = (NSView *)sender;
            }
            if (!posView) {
                posView = [srcVC view];
            }
            NSRect rect = posView ? [posView bounds] : NSZeroRect;
            [srcVC presentViewController:(NSViewController *)destination
                 asPopoverRelativeToRect:rect
                                  ofView:posView
                           preferredEdge:edge
                                behavior:behavior];
        }
    }];
}

@end

APPKIT_EXPORT
@interface NSStoryboardCustomSegueTemplate : NSStoryboardSegueTemplate {
@public
    NSString *_customSegueClassName;
}
@end

@implementation NSStoryboardCustomSegueTemplate

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self && [coder allowsKeyedCoding]) {
        _customSegueClassName = [[coder decodeObjectForKey:@"NSCustomSegueClassName"] copy];
        if (!_customSegueClassName) {
            _customSegueClassName = [[coder decodeObjectForKey:@"UICustomSegueClassName"] copy];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding] && _customSegueClassName) {
        [coder encodeObject:_customSegueClassName forKey:@"NSCustomSegueClassName"];
    }
}

- (void)dealloc {
    [_customSegueClassName release];
    [super dealloc];
}

- (NSStoryboardSegue *)_segueWithSource:(id)source destination:(id)destination sender:(id)sender {
    (void)sender;
    NSString *clsName = _customSegueClassName ?: _segueClassName;
    Class cls = clsName ? NSClassFromString(clsName) : Nil;
    if (!cls || ![cls isSubclassOfClass:[NSStoryboardSegue class]]) {
        cls = [NSStoryboardSegue class];
    }
    return [[[cls alloc] initWithIdentifier:_identifier
                                     source:source
                                destination:destination] autorelease];
}

@end

/* ========================================================================= */
/* NSStoryboardSegue                                                         */
/* ========================================================================= */

@implementation NSStoryboardSegue

+ (instancetype)segueWithIdentifier:(NSStoryboardSegueIdentifier)identifier
                             source:(id)sourceController
                        destination:(id)destinationController
                     performHandler:(void (^)(void))performHandler {
    if (performHandler == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: %s",
                           "performHandler != NULL"];
    }
    NSStoryboardSegue *s = [[[self alloc] initWithIdentifier:identifier
                                                      source:sourceController
                                                 destination:destinationController] autorelease];
    if (s) {
        s->_performHandler = [performHandler copy];
    }
    return s;
}

- (instancetype)initWithIdentifier:(NSStoryboardSegueIdentifier)identifier
                            source:(id)sourceController
                       destination:(id)destinationController {
    if (sourceController == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: %s",
                           "sourceController"];
    }
    if (destinationController == nil) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"Invalid parameter not satisfying: %s",
                           "destinationController"];
    }
    self = [super init];
    if (!self) return nil;
    _identifier = [identifier copy];
    _sourceController = [sourceController retain];
    _destinationController = [destinationController retain];
    return self;
}

- (void)dealloc {
    [_identifier release];
    [_sourceController release];
    [_destinationController release];
    [_performHandler release];
    [_prepareHandler release];
    [super dealloc];
}

- (NSStoryboardSegueIdentifier)identifier { return _identifier; }
- (id)sourceController { return _sourceController; }
- (id)destinationController { return _destinationController; }

- (void (^)(void))performHandler { return _performHandler; }
- (void)setPerformHandler:(void (^)(void))handler {
    if (_performHandler == handler)
        return;
    [_performHandler release];
    _performHandler = [handler copy];
}

- (void (^)(void))prepareHandler { return _prepareHandler; }
- (void)setPrepareHandler:(void (^)(void))handler {
    if (_prepareHandler == handler)
        return;
    [_prepareHandler release];
    _prepareHandler = [handler copy];
}

- (void)perform {
    if (_performHandler) {
        _performHandler();
        return;
    }
    [NSException raise:NSInternalInconsistencyException
                format:@"Could not perform segue with identifier '%@'. "
                       @"A segue must either have a performHandler or it "
                       @"must override -perform.",
                       _identifier];
}

@end

/* ========================================================================= */
/* NSStoryboard                                                              */
/* ========================================================================= */

@implementation NSStoryboard

+ (NSStoryboard *)mainStoryboard {
    static NSStoryboard *sMainStoryboard = nil;
    if (sMainStoryboard) return sMainStoryboard;
    NSBundle *mainBundle = [NSBundle mainBundle];
    NSString *name = [[mainBundle infoDictionary] objectForKey:@"NSMainStoryboardFile"];
    if (!name || [name length] == 0) return nil;
    sMainStoryboard = [[self storyboardWithName:name bundle:mainBundle] retain];
    return sMainStoryboard;
}

+ (id)_invokeActiveCreatorWithCoder:(NSCoder *)coder {
    NSMutableArray *stack = _creatorStack(NO);
    if (!stack || [stack count] == 0) return nil;
    _NSStoryboardCreatorFrame *frame = [stack lastObject];
    if (!frame->_block || frame->_consumed || frame->_inCreator) return nil;
    frame->_consumed = YES;
    frame->_inCreator = YES;
    id result = frame->_block(coder);
    frame->_inCreator = NO;
    return result;
}

+ (NSString *)_locateStoryboardNamed:(NSString *)name inBundle:(NSBundle *)bundle {
    if (!name || [name length] == 0) return nil;
    if (!bundle) bundle = [NSBundle mainBundle];

    NSString *base = [name stringByDeletingPathExtension];
    NSString *path = [bundle pathForResource:base ofType:@"storyboardc"];
    if (path) return path;

    /* Fallback: check Resources/Base.lproj/<name>.storyboardc and Resources/<name>.storyboardc */
    NSString *resDir = [bundle resourcePath];
    if (resDir) {
        NSFileManager *fm = [NSFileManager defaultManager];
        NSString *direct = [resDir stringByAppendingPathComponent:
            [base stringByAppendingPathExtension:@"storyboardc"]];
        if ([fm fileExistsAtPath:direct]) return direct;
        NSString *baseLproj = [[resDir stringByAppendingPathComponent:@"Base.lproj"]
            stringByAppendingPathComponent:[base stringByAppendingPathExtension:@"storyboardc"]];
        if ([fm fileExistsAtPath:baseLproj]) return baseLproj;
    }
    return nil;
}

+ (instancetype)storyboardWithName:(NSStoryboardName)name bundle:(NSBundle *)storyboardBundleOrNil {
    NSBundle *bundle = storyboardBundleOrNil ?: [NSBundle mainBundle];
    NSString *path = [self _locateStoryboardNamed:name inBundle:bundle];
    if (!path) {
        NSLog(@"NSStoryboard: unable to locate %@.storyboardc in bundle %@", name, bundle);
        return nil;
    }
    NSStoryboard *sb = [[[self alloc] init] autorelease];
    sb->_name = [name copy];
    sb->_bundle = [bundle retain];
    sb->_storyboardPath = [path copy];

    NSString *infoPath = [path stringByAppendingPathComponent:@"Info.plist"];
    sb->_infoPlist = [[NSDictionary dictionaryWithContentsOfFile:infoPath] retain];
    if (!sb->_infoPlist) {
        NSLog(@"NSStoryboard: missing or unreadable Info.plist at %@", infoPath);
        return nil;
    }
    return sb;
}

- (void)dealloc {
    [_name release];
    [_bundle release];
    [_storyboardPath release];
    [_infoPlist release];
    [super dealloc];
}

- (NSString *)_mainMenuNibName {
    return [_infoPlist objectForKey:@"NSStoryboardMainMenu"];
}

- (NSString *)_nibPathForSceneNibName:(NSString *)nibName {
    if (!nibName || !_storyboardPath) return nil;
    NSString *fileName = [nibName hasSuffix:@".nib"]
        ? nibName
        : [nibName stringByAppendingPathExtension:@"nib"];
    NSString *path = [_storyboardPath stringByAppendingPathComponent:fileName];
    if ([[NSFileManager defaultManager] fileExistsAtPath:path]) return path;
    return nil;
}

- (BOOL)_instantiateMainMenuWithOwner:(id)owner {
    NSString *menuNibName = [self _mainMenuNibName];
    if (!menuNibName) return NO;
    NSString *nibPath = [self _nibPathForSceneNibName:menuNibName];
    if (!nibPath) return NO;

    NSNib *nib = [[[NSNib alloc] initWithContentsOfFile:nibPath] autorelease];
    if (!nib) return NO;
    NSArray *topLevel = nil;
    return [nib instantiateWithOwner:(owner ?: NSApp) topLevelObjects:&topLevel];
}

- (id)instantiateInitialController {
    return [self instantiateInitialControllerWithCreator:nil];
}

- (id)instantiateInitialControllerWithCreator:(NSStoryboardControllerCreator)block {
    NSString *entryId = [_infoPlist objectForKey:@"NSStoryboardDesignatedEntryPointIdentifier"];
    if (!entryId) return nil;
    return [self instantiateControllerWithIdentifier:entryId creator:block];
}

- (id)instantiateControllerWithIdentifier:(NSStoryboardSceneIdentifier)identifier {
    return [self instantiateControllerWithIdentifier:identifier creator:nil];
}

- (id)instantiateControllerWithIdentifier:(NSStoryboardSceneIdentifier)identifier
                                  creator:(NSStoryboardControllerCreator)block {
    if (!identifier || !_infoPlist) return nil;

    NSDictionary *wcMap = [_infoPlist objectForKey:@"NSWindowControllerIdentifiersToNibNames"];
    NSDictionary *vcMap = [_infoPlist objectForKey:@"NSViewControllerIdentifiersToNibNames"];
    NSString *nibName = [wcMap objectForKey:identifier];
    if (!nibName) nibName = [vcMap objectForKey:identifier];
    if (!nibName) nibName = identifier;

    NSString *nibPath = [self _nibPathForSceneNibName:nibName];
    if (!nibPath) {
        NSLog(@"NSStoryboard: scene nib '%@' not found for identifier '%@' in %@",
              nibName, identifier, _storyboardPath);
        return nil;
    }

    NSNib *nib = [[[NSNib alloc] initWithContentsOfFile:nibPath] autorelease];
    if (!nib) return nil;

    NSArray *topLevel = nil;
    _pushCreatorFrame(block);
    BOOL ok = [nib instantiateWithOwner:self topLevelObjects:&topLevel];
    _popCreatorFrame();
    if (!ok) {
        return nil;
    }

    id controller = nil;
    NSMutableArray *allTemplates = [NSMutableArray array];

    for (id obj in topLevel) {
        if ([obj isKindOfClass:[NSWindowController class]] ||
            [obj isKindOfClass:[NSViewController class]]) {
            if (!controller) controller = obj;
        } else if ([obj isKindOfClass:[NSStoryboardSegueTemplate class]]) {
            [allTemplates addObject:obj];
        }
    }

    /* Fallback: if topLevel only contains an NSWindow, wrap it in NSWindowController */
    if (!controller) {
        for (id obj in topLevel) {
            if ([obj isKindOfClass:[NSWindow class]]) {
                controller = [[[NSWindowController alloc] initWithWindow:(NSWindow *)obj] autorelease];
                break;
            }
        }
    }

    if (!controller) return nil;

    if ([controller respondsToSelector:@selector(_setStoryboard:)]) {
        [controller _setStoryboard:self];
    }

    /* Merge any segue templates decoded directly on the controller */
    if ([controller respondsToSelector:@selector(_storyboardSegueTemplates)]) {
        NSArray *decoded = [controller _storyboardSegueTemplates];
        for (id tmpl in decoded) {
            if ([tmpl isKindOfClass:[NSStoryboardSegueTemplate class]] &&
                [allTemplates indexOfObjectIdenticalTo:tmpl] == NSNotFound) {
                [allTemplates addObject:tmpl];
            }
        }
    }

    NSMutableArray *relSegues = [NSMutableArray array];
    for (NSStoryboardSegueTemplate *tmpl in allTemplates) {
        [tmpl setStoryboard:self];
        if (!tmpl->_controller) {
            tmpl->_controller = controller;
        }
        if ([tmpl isKindOfClass:[NSStoryboardRelationshipSegueTemplate class]]) {
            [relSegues addObject:tmpl];
        } else if ([controller respondsToSelector:@selector(_addStoryboardSegueTemplate:)]) {
            [controller _addStoryboardSegueTemplate:tmpl];
        }
    }

    /* Execute relationship segues (window content, splitView items, tabView items) */
    for (NSStoryboardRelationshipSegueTemplate *seg in relSegues) {
        [seg _performWithSource:controller sender:controller];
    }

    /* Also support Info.plist NSStoryboardRelationships if present */
    NSDictionary *rels = [_infoPlist objectForKey:@"NSStoryboardRelationships"];
    id relEntry = [rels objectForKey:identifier];
    if ([relEntry isKindOfClass:[NSString class]]) {
        if (!([controller isKindOfClass:[NSWindowController class]] &&
              [(NSWindowController *)controller contentViewController] != nil)) {
            id destCtrl = [self instantiateControllerWithIdentifier:(NSString *)relEntry];
            [NSStoryboardRelationshipSegueTemplate _applyRelationship:nil
                                                               source:controller
                                                          destination:destCtrl];
        }
    } else if ([relEntry isKindOfClass:[NSArray class]]) {
        for (id destId in (NSArray *)relEntry) {
            if ([destId isKindOfClass:[NSString class]]) {
                id destCtrl = [self instantiateControllerWithIdentifier:(NSString *)destId];
                [NSStoryboardRelationshipSegueTemplate _applyRelationship:nil
                                                                   source:controller
                                                              destination:destCtrl];
            }
        }
    }

    return controller;
}

@end
