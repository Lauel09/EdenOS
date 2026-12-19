/* SPDX-License-Identifier: MPL-2.0 */
/*
 * NSStoryboard.m -- Clean-room AppKit NSStoryboard & NSStoryboardSegue.
 *
 * Loads compiled .storyboardc bundles (Info.plist + NIBArchive .nib scenes)
 * via UIFoundation's UINibDecoder / NSNib, wires relationship segues
 * (e.g. windowController -> contentViewController), and supports
 * NSMainStoryboardFile launch in NSApplicationMain.
 */

#import <AppKit/NSStoryboard.h>
#import <AppKit/NSNib.h>
#import <AppKit/NSWindowController.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSMenu.h>
#import <AppKit/NSApplication.h>

@interface NSViewController (NSStoryboardPrivate)
- (void)_setStoryboard:(NSStoryboard *)storyboard;
@end

@interface NSWindowController (NSStoryboardPrivate)
- (void)_setStoryboard:(NSStoryboard *)storyboard;
- (void)setContentViewController:(NSViewController *)vc;
@end

/* Decodable segue template classes stored inside compiled .storyboardc nibs */
@interface NSStoryboardSegueTemplate : NSObject <NSCoding> {
@public
    NSString *_identifier;
    NSString *_destinationControllerIdentifier;
    id _controller;
}
- (NSString *)identifier;
- (NSString *)destinationControllerIdentifier;
- (id)controller;
@end

@implementation NSStoryboardSegueTemplate
- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self && [coder allowsKeyedCoding]) {
        _identifier = [[coder decodeObjectForKey:@"NSIdentifier"] copy];
        _destinationControllerIdentifier = [[coder decodeObjectForKey:@"NSDestinationControllerIdentifier"] copy];
        if (!_destinationControllerIdentifier)
            _destinationControllerIdentifier = [[coder decodeObjectForKey:@"UIDestinationViewControllerIdentifier"] copy];
        _controller = [coder decodeObjectForKey:@"NSController"];
    }
    return self;
}
- (void)encodeWithCoder:(NSCoder *)coder { (void)coder; }
- (void)dealloc {
    [_identifier release];
    [_destinationControllerIdentifier release];
    [super dealloc];
}
- (NSString *)identifier { return _identifier; }
- (NSString *)destinationControllerIdentifier { return _destinationControllerIdentifier; }
- (id)controller { return _controller; }
@end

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
        if (!_relationshipName)
            _relationshipName = [[coder decodeObjectForKey:@"NSRelationship"] copy];
    }
    return self;
}
- (void)dealloc {
    [_relationshipName release];
    [super dealloc];
}
- (NSString *)relationshipName { return _relationshipName; }
@end

@interface NSStoryboardShowSegueTemplate : NSStoryboardSegueTemplate
@end
@implementation NSStoryboardShowSegueTemplate
@end

/* ========================================================================= */
/* NSStoryboardSegue                                                         */
/* ========================================================================= */

@implementation NSStoryboardSegue

+ (instancetype)segueWithIdentifier:(NSString *)identifier
                             source:(id)sourceController
                        destination:(id)destinationController
                     performHandler:(void (^)(void))performHandler {
    NSStoryboardSegue *s = [[[self alloc] initWithIdentifier:identifier
                                                      source:sourceController
                                                 destination:destinationController] autorelease];
    if (s && performHandler) {
        s->_performHandler = [performHandler copy];
    }
    return s;
}

- (instancetype)initWithIdentifier:(NSString *)identifier
                            source:(id)sourceController
                       destination:(id)destinationController {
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
    [super dealloc];
}

- (NSString *)identifier { return _identifier; }
- (id)sourceController { return _sourceController; }
- (id)destinationController { return _destinationController; }

- (void)perform {
    if (_performHandler) {
        _performHandler();
        return;
    }
    if ([_sourceController isKindOfClass:[NSWindowController class]] &&
        [_destinationController isKindOfClass:[NSViewController class]]) {
        [(NSWindowController *)_sourceController setContentViewController:(NSViewController *)_destinationController];
    } else if ([_destinationController isKindOfClass:[NSWindowController class]]) {
        [(NSWindowController *)_destinationController showWindow:_sourceController];
    }
}

@end

/* ========================================================================= */
/* NSStoryboard                                                              */
/* ========================================================================= */

@implementation NSStoryboard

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
        NSString *direct = [resDir stringByAppendingPathComponent:[base stringByAppendingPathExtension:@"storyboardc"]];
        if ([fm fileExistsAtPath:direct]) return direct;
        NSString *baseLproj = [[resDir stringByAppendingPathComponent:@"Base.lproj"]
                               stringByAppendingPathComponent:[base stringByAppendingPathExtension:@"storyboardc"]];
        if ([fm fileExistsAtPath:baseLproj]) return baseLproj;
    }
    return nil;
}

+ (NSStoryboard *)storyboardWithName:(NSString *)name bundle:(NSBundle *)storyboardBundleOrNil {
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
    NSString *fileName = [nibName hasSuffix:@".nib"] ? nibName : [nibName stringByAppendingPathExtension:@"nib"];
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
    NSString *entryId = [_infoPlist objectForKey:@"NSStoryboardDesignatedEntryPointIdentifier"];
    if (!entryId) return nil;
    return [self instantiateControllerWithIdentifier:entryId];
}

- (id)instantiateControllerWithIdentifier:(NSString *)identifier {
    if (!identifier || !_infoPlist) return nil;

    NSDictionary *map = [_infoPlist objectForKey:@"NSViewControllerIdentifiersToNibNames"];
    NSString *nibName = [map objectForKey:identifier];
    if (!nibName) nibName = identifier;

    NSString *nibPath = [self _nibPathForSceneNibName:nibName];
    if (!nibPath) {
        NSLog(@"NSStoryboard: scene nib '%@' not found for identifier '%@' in %@", nibName, identifier, _storyboardPath);
        return nil;
    }

    NSNib *nib = [[[NSNib alloc] initWithContentsOfFile:nibPath] autorelease];
    if (!nib) return nil;

    NSArray *topLevel = nil;
    if (![nib instantiateWithOwner:self topLevelObjects:&topLevel]) {
        return nil;
    }

    id controller = nil;
    NSMutableArray *relSegues = [NSMutableArray array];

    for (id obj in topLevel) {
        if ([obj isKindOfClass:[NSWindowController class]] ||
            [obj isKindOfClass:[NSViewController class]]) {
            if (!controller) controller = obj;
        } else if ([obj isKindOfClass:[NSStoryboardRelationshipSegueTemplate class]]) {
            [relSegues addObject:obj];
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

    if ([controller respondsToSelector:@selector(_setStoryboard:)]) {
        [controller _setStoryboard:self];
    }

    /* Resolve relationship segues (e.g. windowController -> contentViewController) */
    for (NSStoryboardRelationshipSegueTemplate *seg in relSegues) {
        NSString *destId = [seg destinationControllerIdentifier];
        if (!destId) continue;
        id destCtrl = [self instantiateControllerWithIdentifier:destId];
        if (!destCtrl) continue;
        NSString *relName = [seg relationshipName];
        if ([controller isKindOfClass:[NSWindowController class]] &&
            [destCtrl isKindOfClass:[NSViewController class]] &&
            (!relName || [relName rangeOfString:@"contentViewController" options:NSCaseInsensitiveSearch].location != NSNotFound)) {
            [(NSWindowController *)controller setContentViewController:(NSViewController *)destCtrl];
        }
    }

    /* Also support Info.plist NSStoryboardWindowControllerRelationships if present */
    if ([controller isKindOfClass:[NSWindowController class]] &&
        [(NSWindowController *)controller contentViewController] == nil) {
        NSDictionary *rels = [_infoPlist objectForKey:@"NSStoryboardRelationships"];
        NSString *destId = [rels objectForKey:identifier];
        if (destId) {
            id destCtrl = [self instantiateControllerWithIdentifier:destId];
            if ([destCtrl isKindOfClass:[NSViewController class]]) {
                [(NSWindowController *)controller setContentViewController:(NSViewController *)destCtrl];
            }
        }
    }

    return controller;
}

@end
