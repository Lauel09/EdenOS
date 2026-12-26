/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAppKitModernAdditions.m -- Modern AppKit constants and classes for macOS ABI parity. */
#import <AppKit/NSAppKitModernAdditions.h>
#import <AppKit/NSAccessibility.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSResponder.h>
#import <AppKit/NSToolbar.h>
#import <objc/runtime.h>
#import <os/lock.h>
#import <stdint.h>
#import <string.h>
#import <unistd.h>

/* --------------------------------------------------------------------------
 * Exported AppKit string constants (values verified against host macOS AppKit)
 * -------------------------------------------------------------------------- */
NSString *const NSAccessibilityLayoutChangedNotification = @"AXLayoutChanged";
NSString *const NSAccessibilityRequiredAttribute = @"AXRequired";
NSString *const NSImageHintCTM = @"NSImageHintCTM";
NSString *const NSMenuDidBeginTrackingNotification = @"NSMenuDidBeginTrackingNotification";
NSString *const NSWindowDidChangeBackingPropertiesNotification =
    @"NSWindowDidChangeBackingPropertiesNotification";
NSString *const NSWorkspaceScreensDidSleepNotification = @"NSWorkspaceScreensDidSleepNotification";
NSString *const NSWorkspaceScreensDidWakeNotification = @"NSWorkspaceScreensDidWakeNotification";

/* --------------------------------------------------------------------------
 * NSAccessibilityUnignoredChildren
 * -------------------------------------------------------------------------- */
NSArray *NSAccessibilityUnignoredChildren(NSArray *originalChildren) {
    if (originalChildren == nil || [originalChildren count] == 0) {
        return [NSArray array];
    }
    NSMutableArray *result = [NSMutableArray arrayWithCapacity:[originalChildren count]];
    for (id child in originalChildren) {
        BOOL ignored = YES;
        /* Eden's NSObject(NSAccessibility) supplies a default implementation to
         * every NSObject, while host macOS leaves plain NSObject without any
         * accessibility methods. Match host behavior for a bare NSObject. */
        if ([child class] != [NSObject class] &&
            [child respondsToSelector:@selector(accessibilityIsIgnored)]) {
            ignored = [child accessibilityIsIgnored];
        }
        if (!ignored) {
            [result addObject:child];
            continue;
        }
        id nested = nil;
        if ([child respondsToSelector:@selector(accessibilityAttributeNames)] &&
            [child respondsToSelector:@selector(accessibilityAttributeValue:)]) {
            NSArray *names = [child accessibilityAttributeNames];
            if ([names containsObject:NSAccessibilityChildrenAttribute]) {
                nested = [child accessibilityAttributeValue:NSAccessibilityChildrenAttribute];
            }
        }
        if (nested == nil && [child respondsToSelector:@selector(accessibilityChildren)]) {
            nested = [child accessibilityChildren];
        }
        if ([nested isKindOfClass:[NSArray class]]) {
            NSArray *flattened = NSAccessibilityUnignoredChildren((NSArray *)nested);
            [result addObjectsFromArray:flattened];
        }
    }
    return result;
}

/* --------------------------------------------------------------------------
 * NSAccessibilityRemoteUIElement
 * -------------------------------------------------------------------------- */
static os_unfair_lock gRemoteUILock = OS_UNFAIR_LOCK_INIT;
static BOOL gIsRemoteUIApp = NO;
static NSMutableSet *gRemoteUIPids = nil;
static uint64_t gRemoteUITokenCounter = 1;

@implementation NSAccessibilityRemoteUIElement

+ (BOOL)isRemoteUIApp {
    os_unfair_lock_lock(&gRemoteUILock);
    BOOL val = gIsRemoteUIApp;
    os_unfair_lock_unlock(&gRemoteUILock);
    return val;
}

+ (void)setRemoteUIApp:(BOOL)flag {
    os_unfair_lock_lock(&gRemoteUILock);
    gIsRemoteUIApp = flag;
    os_unfair_lock_unlock(&gRemoteUILock);
}

+ (void)registerRemoteUIProcessIdentifier:(pid_t)pid {
    os_unfair_lock_lock(&gRemoteUILock);
    if (gRemoteUIPids == nil) {
        gRemoteUIPids = [[NSMutableSet alloc] init];
    }
    [gRemoteUIPids addObject:[NSNumber numberWithInt:(int)pid]];
    os_unfair_lock_unlock(&gRemoteUILock);
}

+ (void)unregisterRemoteUIProcessIdentifier:(pid_t)pid {
    os_unfair_lock_lock(&gRemoteUILock);
    if (gRemoteUIPids != nil) {
        [gRemoteUIPids removeObject:[NSNumber numberWithInt:(int)pid]];
    }
    os_unfair_lock_unlock(&gRemoteUILock);
}

+ (NSData *)remoteTokenForLocalUIElement:(id)element {
    if (element == nil) {
        return [NSData data];
    }
    BOOL isUIElement = [element isKindOfClass:[NSResponder class]] ||
                       [element isKindOfClass:[NSAccessibilityElement class]];
    if (!isUIElement) {
        return [NSData data];
    }
    unsigned char buf[20];
    memset(buf, 0, sizeof(buf));
    int32_t pid = (int32_t)getpid();
    memcpy(buf, &pid, sizeof(pid));
    buf[8] = 'o';
    buf[9] = 'c';
    buf[10] = 'o';
    buf[11] = 'c';
    os_unfair_lock_lock(&gRemoteUILock);
    uint64_t tokenId = gRemoteUITokenCounter++;
    os_unfair_lock_unlock(&gRemoteUILock);
    memcpy(buf + 12, &tokenId, sizeof(tokenId));
    return [NSData dataWithBytes:buf length:sizeof(buf)];
}

- (instancetype)initWithRemoteToken:(NSData *)token {
    self = [super init];
    if (self != nil) {
        _elementRef = NULL;
        _processIdentifier = 0;
        _windowUIElement = nil;
        _topLevelUIElement = nil;
        _presenterView = nil;
        if (token != nil && [token length] >= sizeof(int32_t)) {
            int32_t pid = 0;
            memcpy(&pid, [token bytes], sizeof(pid));
            _processIdentifier = (pid_t)pid;
        }
    }
    return self;
}

- (instancetype)initWithAXUIElement:(void *)element {
    self = [super init];
    if (self != nil) {
        _elementRef = element;
        _processIdentifier = 0;
        _windowUIElement = nil;
        _topLevelUIElement = nil;
        _presenterView = nil;
    }
    return self;
}

- (void)dealloc {
    [_windowUIElement release];
    [_topLevelUIElement release];
    [_presenterView release];
    [super dealloc];
}

- (void *)AXUIElement {
    return _elementRef;
}

- (pid_t)processIdentifier {
    return _processIdentifier;
}

- (id)topLevelUIElement {
    return _topLevelUIElement;
}

- (void)setTopLevelUIElement:(id)element {
    if (_topLevelUIElement != element) {
        [_topLevelUIElement release];
        _topLevelUIElement = [element retain];
    }
}

- (id)windowUIElement {
    return _windowUIElement;
}

- (void)setWindowUIElement:(id)element {
    if (_windowUIElement != element) {
        [_windowUIElement release];
        _windowUIElement = [element retain];
    }
}

- (NSView *)presenterView {
    return _presenterView;
}

- (void)setPresenterView:(NSView *)view {
    if (_presenterView != view) {
        [_presenterView release];
        _presenterView = [view retain];
    }
}

- (BOOL)accessibilityIsIgnored {
    return NO;
}

- (NSArray *)accessibilityAttributeNames {
    return [NSArray arrayWithObjects:NSAccessibilityWindowAttribute,
                                     NSAccessibilityTopLevelUIElementAttribute, nil];
}

- (id)accessibilityAttributeValue:(NSString *)attribute {
    if ([attribute isEqualToString:NSAccessibilityWindowAttribute]) {
        return _windowUIElement;
    }
    if ([attribute isEqualToString:NSAccessibilityTopLevelUIElementAttribute]) {
        return _topLevelUIElement;
    }
    return nil;
}

- (BOOL)accessibilityIsAttributeSettable:(NSString *)attribute {
    (void)attribute;
    return NO;
}

- (id)accessibilityHitTest:(NSPoint)point {
    (void)point;
    return self;
}

- (id)accessibilityFocusedUIElement {
    return self;
}

@end

/* --------------------------------------------------------------------------
 * NSGlassEffectContainerView
 * -------------------------------------------------------------------------- */
@implementation NSGlassEffectContainerView

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _contentView = nil;
        _spacing = 0.0;
    }
    return self;
}

- (void)dealloc {
    [_contentView release];
    [super dealloc];
}

- (NSView *)contentView {
    return _contentView;
}

- (void)setContentView:(NSView *)contentView {
    if (_contentView == contentView) {
        return;
    }
    if ([_contentView superview] == self) {
        [_contentView removeFromSuperview];
    }
    [_contentView release];
    _contentView = [contentView retain];
    if (_contentView != nil) {
        [_contentView setFrame:[self bounds]];
        [self addSubview:_contentView];
    }
}

- (CGFloat)spacing {
    return _spacing;
}

- (void)setSpacing:(CGFloat)spacing {
    _spacing = spacing;
}

@end

/* --------------------------------------------------------------------------
 * NSSplitViewItemAccessoryViewController
 * -------------------------------------------------------------------------- */
@implementation NSSplitViewItemAccessoryViewController

- (id)init {
    return [self initWithNibName:nil bundle:nil];
}

- (id)initWithNibName:(NSString *)nibNameOrNil bundle:(NSBundle *)nibBundleOrNil {
    self = [super initWithNibName:nibNameOrNil bundle:nibBundleOrNil];
    if (self) {
        _hidden = NO;
        _automaticallyAppliesContentInsets = YES;
    }
    return self;
}

- (BOOL)isHidden {
    return _hidden;
}

- (void)setHidden:(BOOL)hidden {
    _hidden = hidden;
}

- (BOOL)automaticallyAppliesContentInsets {
    return _automaticallyAppliesContentInsets;
}

- (void)setAutomaticallyAppliesContentInsets:(BOOL)flag {
    _automaticallyAppliesContentInsets = flag;
}

@end

/* --------------------------------------------------------------------------
 * NSWritingToolsCoordinator
 * -------------------------------------------------------------------------- */
@implementation NSWritingToolsCoordinator

+ (BOOL)isWritingToolsAvailable {
    /* Opt-in privacy policy: Apple Intelligence / Writing Tools off by default. */
    return NO;
}

- (instancetype)init {
    return [self initWithDelegate:nil];
}

- (instancetype)initWithDelegate:(id)delegate {
    self = [super init];
    if (self) {
        _delegate = delegate;
        _state = NSWritingToolsCoordinatorStateInactive;
        _preferredBehavior = 0;
        _preferredResultOptions = 0;
        _includesTextListMarkers = NO;
    }
    return self;
}

- (id)delegate {
    return _delegate;
}

- (NSView *)view {
    return _view;
}

- (NSView *)effectContainerView {
    return _effectContainerView;
}

- (void)setEffectContainerView:(NSView *)view {
    _effectContainerView = view;
}

- (NSView *)decorationContainerView {
    return _decorationContainerView;
}

- (void)setDecorationContainerView:(NSView *)view {
    _decorationContainerView = view;
}

- (NSWritingToolsCoordinatorState)state {
    return _state;
}

- (void)stopWritingTools {
    _state = NSWritingToolsCoordinatorStateInactive;
}

- (NSInteger)preferredBehavior {
    return _preferredBehavior;
}

- (void)setPreferredBehavior:(NSInteger)behavior {
    _preferredBehavior = behavior;
}

- (NSInteger)behavior {
    return _preferredBehavior == 0 ? 1 : _preferredBehavior;
}

- (NSUInteger)preferredResultOptions {
    return _preferredResultOptions;
}

- (void)setPreferredResultOptions:(NSUInteger)options {
    _preferredResultOptions = options;
}

- (NSUInteger)resultOptions {
    return _preferredResultOptions == 0 ? 15 : _preferredResultOptions;
}

- (BOOL)includesTextListMarkers {
    return _includesTextListMarkers;
}

- (void)setIncludesTextListMarkers:(BOOL)flag {
    _includesTextListMarkers = flag;
}

- (void)updateRange:(NSRange)range
           withText:(NSAttributedString *)replacementText
             reason:(NSInteger)reason
    forContextWithIdentifier:(id)contextID {
    (void)range;
    (void)replacementText;
    (void)reason;
    (void)contextID;
}

- (void)updateForReflowedTextInContextWithIdentifier:(id)contextID {
    (void)contextID;
}

@end
