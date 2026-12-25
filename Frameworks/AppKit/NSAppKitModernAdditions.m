/* SPDX-License-Identifier: MPL-2.0
 * NSAppKitModernAdditions.m -- Modern AppKit constants and classes for macOS ABI parity.
 */
#import <AppKit/NSAppKitModernAdditions.h>
#import <AppKit/NSAccessibility.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSToolbar.h>
#import <AppKit/NSWindow.h>
#import <dispatch/dispatch.h>
#import <objc/runtime.h>
#import <os/lock.h>
#import <stdint.h>
#import <string.h>
#import <unistd.h>

/* --------------------------------------------------------------------------
 * Exported AppKit string constants (values verified against host macOS AppKit)
 * -------------------------------------------------------------------------- */
NSString *const NSAllRomanInputSourcesLocaleIdentifier = @"NSAllRomanInputSourcesLocaleIdentifier";
NSString *const NSFontDescriptorSystemDesignSerif = @"NSCTFontUIFontDesignSerif";
NSString *const NSTextContentTypeURL = @"url";
NSString *const NSToolbarInspectorTrackingSeparatorItemIdentifier =
    @"NSToolbarInspectorTrackingSeparatorItemIdentifier";
NSString *const NSToolbarSidebarTrackingSeparatorItemIdentifier =
    @"NSToolbarSidebarTrackingSeparatorItemIdentifier";
NSString *const NSToolbarToggleInspectorItemIdentifier = @"NSToolbarToggleInspectorItem";
NSString *const NSToolbarToggleSidebarItemIdentifier = @"NSToolbarToggleSidebarItem";
NSString *const NSToolbarWritingToolsItemIdentifier = @"NSToolbarWritingToolsItem";
NSString *const NSWindowDidExitVersionBrowserNotification =
    @"NSWindowDidExitVersionBrowserNotification";
NSString *const NSWindowWillEnterVersionBrowserNotification =
    @"NSWindowWillEnterVersionBrowserNotification";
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
        BOOL ignored = NO;
        if ([child respondsToSelector:@selector(accessibilityIsIgnored)]) {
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
            [result addObjectsFromArray:(NSArray *)nested];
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
    return nil;
}

@end

/* --------------------------------------------------------------------------
 * NSColorSampler
 * -------------------------------------------------------------------------- */
@implementation NSColorSampler

- (void)showSamplerWithSelectionHandler:(void (^)(NSColor *selectedColor))selectionHandler {
    if (selectionHandler == nil) {
        return;
    }
    void (^handlerCopy)(NSColor *) = [selectionHandler copy];
    dispatch_async(dispatch_get_main_queue(), ^{
        handlerCopy(nil);
        [handlerCopy release];
    });
}

- (void)selectedColor:(NSColor *)color {
    (void)color;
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
 * NSMenuItemBadge
 * -------------------------------------------------------------------------- */
@implementation NSMenuItemBadge

+ (instancetype)updatesWithCount:(NSInteger)itemCount {
    return [[[self alloc] initWithCount:itemCount type:NSMenuItemBadgeTypeUpdates] autorelease];
}

+ (instancetype)newItemsWithCount:(NSInteger)itemCount {
    return [[[self alloc] initWithCount:itemCount type:NSMenuItemBadgeTypeNewItems] autorelease];
}

+ (instancetype)alertsWithCount:(NSInteger)itemCount {
    return [[[self alloc] initWithCount:itemCount type:NSMenuItemBadgeTypeAlerts] autorelease];
}

- (instancetype)initWithCount:(NSInteger)itemCount type:(NSMenuItemBadgeType)type {
    self = [super init];
    if (self) {
        _itemCount = itemCount;
        _type = type;
        switch (type) {
            case NSMenuItemBadgeTypeUpdates:
                _stringValue = [[NSString alloc]
                    initWithFormat:@"%ld %@", (long)itemCount,
                                   itemCount == 1 ? @"update" : @"updates"];
                break;
            case NSMenuItemBadgeTypeNewItems:
                _stringValue = [[NSString alloc]
                    initWithFormat:@"%ld %@", (long)itemCount,
                                   itemCount == 1 ? @"new item" : @"new items"];
                break;
            case NSMenuItemBadgeTypeAlerts:
                _stringValue = [[NSString alloc]
                    initWithFormat:@"%ld %@", (long)itemCount,
                                   itemCount == 1 ? @"alert" : @"alerts"];
                break;
            case NSMenuItemBadgeTypeNone:
            default:
                _stringValue = [[NSString alloc] initWithFormat:@"%ld", (long)itemCount];
                break;
        }
    }
    return self;
}

- (instancetype)initWithCount:(NSInteger)itemCount {
    return [self initWithCount:itemCount type:NSMenuItemBadgeTypeNone];
}

- (instancetype)initWithString:(NSString *)string {
    self = [super init];
    if (self) {
        _itemCount = 0;
        _type = NSMenuItemBadgeTypeNone;
        _stringValue = [string copy];
    }
    return self;
}

- (void)dealloc {
    [_stringValue release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSMenuItemBadge *copy = [[[self class] allocWithZone:zone] init];
    if (copy) {
        copy->_itemCount = _itemCount;
        copy->_type = _type;
        copy->_stringValue = [_stringValue copyWithZone:zone];
    }
    return copy;
}

- (NSInteger)itemCount {
    return _itemCount;
}

- (NSMenuItemBadgeType)type {
    return _type;
}

- (NSString *)stringValue {
    return _stringValue;
}

@end

/* --------------------------------------------------------------------------
 * NSMenuToolbarItem
 * -------------------------------------------------------------------------- */
@implementation NSMenuToolbarItem

- (id)initWithItemIdentifier:(NSString *)identifier {
    self = [super initWithItemIdentifier:identifier];
    if (self) {
        _menu = [[NSMenu alloc] initWithTitle:@""];
        _showsIndicator = YES;
    }
    return self;
}

- (void)dealloc {
    [_menu release];
    [super dealloc];
}

- (NSMenu *)menu {
    return _menu;
}

- (void)setMenu:(NSMenu *)menu {
    if (_menu != menu) {
        [_menu release];
        _menu = [menu retain];
    }
}

- (BOOL)showsIndicator {
    return _showsIndicator;
}

- (void)setShowsIndicator:(BOOL)showsIndicator {
    _showsIndicator = showsIndicator;
}

@end

/* --------------------------------------------------------------------------
 * NSSharingServicePickerToolbarItem
 * -------------------------------------------------------------------------- */
@implementation NSSharingServicePickerToolbarItem

- (id)initWithItemIdentifier:(NSString *)identifier {
    self = [super initWithItemIdentifier:identifier];
    if (self) {
        _sharingDelegate = nil;
    }
    return self;
}

- (id)delegate {
    return _sharingDelegate;
}

- (void)setDelegate:(id)delegate {
    _sharingDelegate = delegate;
}

@end

/* --------------------------------------------------------------------------
 * NSSliderAccessoryBehavior & NSSliderAccessory
 * -------------------------------------------------------------------------- */
@implementation NSSliderAccessoryBehavior

+ (NSSliderAccessoryBehavior *)automaticBehavior {
    NSSliderAccessoryBehavior *b = [[[self alloc] init] autorelease];
    b->_kind = 0;
    return b;
}

+ (NSSliderAccessoryBehavior *)valueStepBehavior {
    NSSliderAccessoryBehavior *b = [[[self alloc] init] autorelease];
    b->_kind = 1;
    return b;
}

+ (NSSliderAccessoryBehavior *)valueResetBehavior {
    NSSliderAccessoryBehavior *b = [[[self alloc] init] autorelease];
    b->_kind = 2;
    return b;
}

+ (NSSliderAccessoryBehavior *)behaviorWithTarget:(id)target action:(SEL)action {
    NSSliderAccessoryBehavior *b = [[[self alloc] init] autorelease];
    b->_kind = 3;
    b->_target = target;
    b->_action = action;
    return b;
}

+ (NSSliderAccessoryBehavior *)behaviorWithHandler:(void (^)(NSSliderAccessory *))handler {
    NSSliderAccessoryBehavior *b = [[[self alloc] init] autorelease];
    b->_kind = 4;
    b->_handler = [handler copy];
    return b;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self) {
        _kind = [coder decodeIntegerForKey:@"NSSliderAccessoryBehaviorKind"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeInteger:_kind forKey:@"NSSliderAccessoryBehaviorKind"];
}

- (id)copyWithZone:(NSZone *)zone {
    NSSliderAccessoryBehavior *copy = [[[self class] allocWithZone:zone] init];
    if (copy) {
        copy->_kind = _kind;
        copy->_target = _target;
        copy->_action = _action;
        copy->_handler = [_handler copy];
    }
    return copy;
}

- (void)dealloc {
    [_handler release];
    [super dealloc];
}

- (void)handleAction:(NSSliderAccessory *)sender {
    if (_handler) {
        _handler(sender);
    } else if (_target && _action && [_target respondsToSelector:_action]) {
        [_target performSelector:_action withObject:sender];
    }
}

@end

@implementation NSSliderAccessory

+ (NSSliderAccessory *)accessoryWithImage:(NSImage *)image {
    NSSliderAccessory *acc = [[[self alloc] init] autorelease];
    acc->_image = [image retain];
    return acc;
}

- (id)init {
    self = [super init];
    if (self) {
        _behavior = [[NSSliderAccessoryBehavior automaticBehavior] retain];
        _enabled = YES;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self) {
        if ([coder containsValueForKey:@"NSEnabled"]) {
            _enabled = [coder decodeBoolForKey:@"NSEnabled"];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [coder encodeBool:_enabled forKey:@"NSEnabled"];
}

- (void)dealloc {
    [_image release];
    [_behavior release];
    [super dealloc];
}

- (NSSliderAccessoryBehavior *)behavior {
    return _behavior;
}

- (void)setBehavior:(NSSliderAccessoryBehavior *)behavior {
    if (_behavior != behavior) {
        [_behavior release];
        _behavior = behavior ? [behavior copy] : [[NSSliderAccessoryBehavior automaticBehavior] retain];
    }
}

- (BOOL)isEnabled {
    return _enabled;
}

- (void)setEnabled:(BOOL)enabled {
    _enabled = enabled;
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

- (void)viewWillAppear {
    [super viewWillAppear];
}

- (void)viewDidAppear {
    [super viewDidAppear];
}

- (void)viewWillDisappear {
    [super viewWillDisappear];
}

- (void)viewDidDisappear {
    [super viewDidDisappear];
}

@end

/* --------------------------------------------------------------------------
 * NSTabViewItem (NSAppKitModernAdditions)
 * -------------------------------------------------------------------------- */
static const char kNSTabViewItemViewControllerKey = 0;

@implementation NSTabViewItem (NSAppKitModernAdditions)

+ (instancetype)tabViewItemWithViewController:(NSViewController *)viewController {
    NSTabViewItem *item = [[[self alloc] initWithIdentifier:viewController] autorelease];
    [item setViewController:viewController];
    if ([viewController title] != nil) {
        [item setLabel:[viewController title]];
    }
    return item;
}

- (NSViewController *)viewController {
    return objc_getAssociatedObject(self, &kNSTabViewItemViewControllerKey);
}

- (void)setViewController:(NSViewController *)viewController {
    objc_setAssociatedObject(self, &kNSTabViewItemViewControllerKey, viewController,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (viewController != nil && [self view] == nil) {
        NSView *vcView = [viewController view];
        if (vcView != nil) {
            [self setView:vcView];
        }
    }
}

@end

/* --------------------------------------------------------------------------
 * NSTabViewController
 * -------------------------------------------------------------------------- */
@implementation NSTabViewController

- (id)init {
    return [self initWithNibName:nil bundle:nil];
}

- (id)initWithNibName:(NSString *)nibNameOrNil bundle:(NSBundle *)nibBundleOrNil {
    self = [super initWithNibName:nibNameOrNil bundle:nibBundleOrNil];
    if (self) {
        _tabStyle = NSTabViewControllerTabStyleSegmentedControlOnTop;
        _transitionOptions = 0;
        _canPropagateSelectedChildViewControllerTitle = YES;
        _tabViewItems = [[NSMutableArray alloc] init];
        _selectedTabViewItemIndex = -1;
    }
    return self;
}

- (void)dealloc {
    [_tabView setDelegate:nil];
    [_tabView release];
    [_tabViewItems release];
    [super dealloc];
}

- (NSTabViewControllerTabStyle)tabStyle {
    return _tabStyle;
}

- (void)setTabStyle:(NSTabViewControllerTabStyle)tabStyle {
    _tabStyle = tabStyle;
}

- (NSTabView *)tabView {
    if (_tabView == nil) {
        _tabView = [[NSTabView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 480.0, 320.0)];
        [_tabView setDelegate:self];
    }
    return _tabView;
}

- (void)setTabView:(NSTabView *)tabView {
    if (_tabView != tabView) {
        [_tabView setDelegate:nil];
        [_tabView release];
        _tabView = [tabView retain];
        [_tabView setDelegate:self];
    }
}

- (NSUInteger)transitionOptions {
    return _transitionOptions;
}

- (void)setTransitionOptions:(NSUInteger)options {
    _transitionOptions = options;
}

- (BOOL)canPropagateSelectedChildViewControllerTitle {
    return _canPropagateSelectedChildViewControllerTitle;
}

- (void)setCanPropagateSelectedChildViewControllerTitle:(BOOL)flag {
    _canPropagateSelectedChildViewControllerTitle = flag;
}

- (NSArray *)tabViewItems {
    return [[_tabViewItems copy] autorelease];
}

- (void)setTabViewItems:(NSArray *)items {
    while ([_tabViewItems count] > 0) {
        [self removeTabViewItem:[_tabViewItems lastObject]];
    }
    for (NSTabViewItem *item in items) {
        [self addTabViewItem:item];
    }
}

- (NSInteger)selectedTabViewItemIndex {
    return _selectedTabViewItemIndex;
}

- (void)setSelectedTabViewItemIndex:(NSInteger)index {
    if (index < 0 || (NSUInteger)index >= [_tabViewItems count]) {
        _selectedTabViewItemIndex = -1;
        return;
    }
    _selectedTabViewItemIndex = index;
    if (_tabView != nil && index < [_tabView numberOfTabViewItems]) {
        [_tabView selectTabViewItemAtIndex:index];
    }
}

- (void)addTabViewItem:(NSTabViewItem *)tabViewItem {
    [self insertTabViewItem:tabViewItem atIndex:(NSInteger)[_tabViewItems count]];
}

- (void)insertTabViewItem:(NSTabViewItem *)tabViewItem atIndex:(NSInteger)index {
    if (tabViewItem == nil) {
        return;
    }
    if (index < 0) {
        index = 0;
    }
    if ((NSUInteger)index > [_tabViewItems count]) {
        index = (NSInteger)[_tabViewItems count];
    }
    [_tabViewItems insertObject:tabViewItem atIndex:(NSUInteger)index];
    if (_tabView != nil) {
        [_tabView insertTabViewItem:tabViewItem atIndex:index];
    }
    if (_selectedTabViewItemIndex < 0 && [_tabViewItems count] == 1) {
        _selectedTabViewItemIndex = 0;
    }
}

- (void)removeTabViewItem:(NSTabViewItem *)tabViewItem {
    if (tabViewItem == nil) {
        return;
    }
    NSUInteger idx = [_tabViewItems indexOfObject:tabViewItem];
    if (idx == NSNotFound) {
        return;
    }
    [_tabViewItems removeObjectAtIndex:idx];
    if (_tabView != nil) {
        [_tabView removeTabViewItem:tabViewItem];
    }
    if ([_tabViewItems count] == 0) {
        _selectedTabViewItemIndex = -1;
    } else if (_selectedTabViewItemIndex >= (NSInteger)[_tabViewItems count]) {
        _selectedTabViewItemIndex = (NSInteger)[_tabViewItems count] - 1;
    }
}

- (NSTabViewItem *)tabViewItemForViewController:(NSViewController *)viewController {
    if (viewController == nil) {
        return nil;
    }
    for (NSTabViewItem *item in _tabViewItems) {
        if ([item viewController] == viewController) {
            return item;
        }
    }
    return nil;
}

- (void)loadView {
    [self setView:[self tabView]];
}

- (void)viewDidLoad {
    [super viewDidLoad];
}

- (BOOL)tabView:(NSTabView *)tabView shouldSelectTabViewItem:(NSTabViewItem *)tabViewItem {
    (void)tabView;
    (void)tabViewItem;
    return YES;
}

- (void)tabView:(NSTabView *)tabView willSelectTabViewItem:(NSTabViewItem *)tabViewItem {
    (void)tabView;
    (void)tabViewItem;
}

- (void)tabView:(NSTabView *)tabView didSelectTabViewItem:(NSTabViewItem *)tabViewItem {
    (void)tabView;
    NSUInteger idx = tabViewItem ? [_tabViewItems indexOfObject:tabViewItem] : NSNotFound;
    _selectedTabViewItemIndex = (idx == NSNotFound) ? -1 : (NSInteger)idx;
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
     itemForItemIdentifier:(NSString *)itemIdentifier
 willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    return [[[NSToolbarItem alloc] initWithItemIdentifier:itemIdentifier] autorelease];
}

- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray array];
}

- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray array];
}

- (NSArray *)toolbarSelectableItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray array];
}

@end

/* --------------------------------------------------------------------------
 * NSTextInsertionIndicator
 * -------------------------------------------------------------------------- */
@implementation NSTextInsertionIndicator

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        _displayMode = NSTextInsertionIndicatorDisplayModeAutomatic;
        _automaticModeOptions = NSTextInsertionIndicatorAutomaticModeOptionsShowEffectsView;
        _color = [[NSColor controlAccentColor] copy];
        if (_color == nil) {
            _color = [[NSColor blackColor] copy];
        }
        _effectsViewInserter = nil;
    }
    return self;
}

- (void)dealloc {
    [_color release];
    [_effectsViewInserter release];
    [super dealloc];
}

- (NSTextInsertionIndicatorDisplayMode)displayMode {
    return _displayMode;
}

- (void)setDisplayMode:(NSTextInsertionIndicatorDisplayMode)mode {
    _displayMode = mode;
}

- (NSColor *)color {
    return _color;
}

- (void)setColor:(NSColor *)color {
    [_color release];
    if (color != nil) {
        _color = [color copy];
    } else {
        _color = [[NSColor controlAccentColor] copy];
        if (_color == nil) {
            _color = [[NSColor blackColor] copy];
        }
    }
}

- (NSTextInsertionIndicatorAutomaticModeOptions)automaticModeOptions {
    return _automaticModeOptions;
}

- (void)setAutomaticModeOptions:(NSTextInsertionIndicatorAutomaticModeOptions)options {
    _automaticModeOptions = options;
}

- (void (^)(NSView *))effectsViewInserter {
    return _effectsViewInserter;
}

- (void)setEffectsViewInserter:(void (^)(NSView *))inserter {
    if (_effectsViewInserter != inserter) {
        [_effectsViewInserter release];
        _effectsViewInserter = [inserter copy];
    }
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
