/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSTouchBar.h>
#import <AppKit/NSClickGestureRecognizer.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSResponder.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSPanel.h>
#import <AppKit/NSPopover.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSSlider.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSColorList.h>
#import <AppKit/NSTextField.h>
#import <AppKit/NSImageView.h>
#import <AppKit/NSNib.h>
#import <dispatch/dispatch.h>
#import <float.h>
#import <objc/runtime.h>

NSTouchBarItemIdentifier const NSTouchBarItemIdentifierCharacterPicker = @"NSTouchBarItemIdentifierCharacterPicker";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFixedSpaceLarge = @"NSTouchBarItemIdentifierFixedSpaceLarge";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFixedSpaceSmall = @"NSTouchBarItemIdentifierFixedSpaceSmall";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFlexibleSpace   = @"NSTouchBarItemIdentifierFlexibleSpace";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierOtherItemsProxy = @"NSTouchBarItemIdentifierOtherItemsProxy";

static char kTouchBarVisibleKey;
static char kTouchBarItemVisibleKey;
static char kTouchBarPopoverKey;
static char kViewCandidateListTouchBarItemKey;

@implementation NSTouchBar

+ (BOOL)isAutomaticCustomizeTouchBarMenuItemEnabled {
    return [[NSApplication sharedApplication] isAutomaticCustomizeTouchBarMenuItemEnabled];
}

+ (void)setAutomaticCustomizeTouchBarMenuItemEnabled:(BOOL)flag {
    [[NSApplication sharedApplication] setAutomaticCustomizeTouchBarMenuItemEnabled:flag];
}

- (id)init {
    self = [super init];
    if (self) {
        _defaultItemIdentifiers = [[NSArray alloc] init];
        _itemIdentifiers = [[NSArray alloc] init];
        _customizationAllowedItemIdentifiers = [[NSArray alloc] init];
        _customizationRequiredItemIdentifiers = [[NSArray alloc] init];
        _templateItems = [[NSSet alloc] init];
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self && [coder allowsKeyedCoding]) {
        id defIds = [coder decodeObjectForKey:@"NSDefaultItemIdentifiers"];
        if ([defIds isKindOfClass:[NSArray class]])
            [self setDefaultItemIdentifiers:defIds];
        id custId = [coder decodeObjectForKey:@"NSCustomizationIdentifier"];
        if ([custId isKindOfClass:[NSString class]])
            [self setCustomizationIdentifier:custId];
        id allowed = [coder decodeObjectForKey:@"NSCustomizationAllowedItemIdentifiers"];
        if ([allowed isKindOfClass:[NSArray class]])
            [self setCustomizationAllowedItemIdentifiers:allowed];
        id required = [coder decodeObjectForKey:@"NSCustomizationRequiredItemIdentifiers"];
        if ([required isKindOfClass:[NSArray class]])
            [self setCustomizationRequiredItemIdentifiers:required];
        id items = [coder decodeObjectForKey:@"NSItemIdentifiers"];
        if ([items isKindOfClass:[NSArray class]]) {
            [_itemIdentifiers release];
            _itemIdentifiers = [items copy];
        }
        id principal = [coder decodeObjectForKey:@"NSPrincipalItemIdentifier"];
        if ([principal isKindOfClass:[NSString class]])
            [self setPrincipalItemIdentifier:principal];
        id escape = [coder decodeObjectForKey:@"NSEscapeKeyReplacementItemIdentifier"];
        if ([escape isKindOfClass:[NSString class]])
            [self setEscapeKeyReplacementItemIdentifier:escape];
        id templates = [coder decodeObjectForKey:@"NSTemplateItems"];
        if ([templates isKindOfClass:[NSSet class]])
            [self setTemplateItems:templates];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    // Fixed encodeWithCoder: to archive all touch bar configuration because allowed, required, principal and escape identifiers were lost.
    if (![coder allowsKeyedCoding])
        return;
    if (_defaultItemIdentifiers)
        [coder encodeObject:_defaultItemIdentifiers forKey:@"NSDefaultItemIdentifiers"];
    if (_customizationIdentifier)
        [coder encodeObject:_customizationIdentifier forKey:@"NSCustomizationIdentifier"];
    if (_customizationAllowedItemIdentifiers)
        [coder encodeObject:_customizationAllowedItemIdentifiers forKey:@"NSCustomizationAllowedItemIdentifiers"];
    if (_customizationRequiredItemIdentifiers)
        [coder encodeObject:_customizationRequiredItemIdentifiers forKey:@"NSCustomizationRequiredItemIdentifiers"];
    if (_itemIdentifiers)
        [coder encodeObject:_itemIdentifiers forKey:@"NSItemIdentifiers"];
    if (_principalItemIdentifier)
        [coder encodeObject:_principalItemIdentifier forKey:@"NSPrincipalItemIdentifier"];
    if (_escapeKeyReplacementItemIdentifier)
        [coder encodeObject:_escapeKeyReplacementItemIdentifier forKey:@"NSEscapeKeyReplacementItemIdentifier"];
    if (_templateItems)
        [coder encodeObject:_templateItems forKey:@"NSTemplateItems"];
}

- (void)dealloc {
    [_customizationIdentifier release];
    [_customizationAllowedItemIdentifiers release];
    [_customizationRequiredItemIdentifiers release];
    [_defaultItemIdentifiers release];
    [_itemIdentifiers release];
    [_principalItemIdentifier release];
    [_escapeKeyReplacementItemIdentifier release];
    [_templateItems release];
    [super dealloc];
}

- (NSTouchBarCustomizationIdentifier)customizationIdentifier { return _customizationIdentifier; }
- (void)setCustomizationIdentifier:(NSTouchBarCustomizationIdentifier)identifier {
    identifier = [identifier copy];
    [_customizationIdentifier release];
    _customizationIdentifier = identifier;
}

- (NSArray *)customizationAllowedItemIdentifiers { return _customizationAllowedItemIdentifiers; }
- (void)setCustomizationAllowedItemIdentifiers:(NSArray *)identifiers {
    identifiers = [identifiers copy];
    [_customizationAllowedItemIdentifiers release];
    _customizationAllowedItemIdentifiers = identifiers ? identifiers : [[NSArray alloc] init];
}

- (NSArray *)customizationRequiredItemIdentifiers { return _customizationRequiredItemIdentifiers; }
- (void)setCustomizationRequiredItemIdentifiers:(NSArray *)identifiers {
    identifiers = [identifiers copy];
    [_customizationRequiredItemIdentifiers release];
    _customizationRequiredItemIdentifiers = identifiers ? identifiers : [[NSArray alloc] init];
}

- (NSArray *)defaultItemIdentifiers { return _defaultItemIdentifiers; }
- (void)setDefaultItemIdentifiers:(NSArray *)identifiers {
    identifiers = [identifiers copy];
    [_defaultItemIdentifiers release];
    _defaultItemIdentifiers = identifiers ? identifiers : [[NSArray alloc] init];
    [_itemIdentifiers release];
    _itemIdentifiers = [_defaultItemIdentifiers copy];
}

- (NSArray *)itemIdentifiers {
    return _itemIdentifiers ? _itemIdentifiers : _defaultItemIdentifiers;
}

- (NSTouchBarItemIdentifier)principalItemIdentifier { return _principalItemIdentifier; }
- (void)setPrincipalItemIdentifier:(NSTouchBarItemIdentifier)identifier {
    identifier = [identifier copy];
    [_principalItemIdentifier release];
    _principalItemIdentifier = identifier;
}

- (NSTouchBarItemIdentifier)escapeKeyReplacementItemIdentifier { return _escapeKeyReplacementItemIdentifier; }
- (void)setEscapeKeyReplacementItemIdentifier:(NSTouchBarItemIdentifier)identifier {
    identifier = [identifier copy];
    [_escapeKeyReplacementItemIdentifier release];
    _escapeKeyReplacementItemIdentifier = identifier;
}

- (NSSet *)templateItems { return _templateItems; }
- (void)setTemplateItems:(NSSet *)items {
    items = [items copy];
    [_templateItems release];
    _templateItems = items ? items : [[NSSet alloc] init];
}

- (id<NSTouchBarDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSTouchBarDelegate>)delegate { _delegate = delegate; }

- (BOOL)isVisible {
    return [objc_getAssociatedObject(self, &kTouchBarVisibleKey) boolValue];
}

- (NSTouchBarItem *)itemForIdentifier:(NSTouchBarItemIdentifier)identifier {
    if (identifier == nil)
        return nil;
    for (NSTouchBarItem *item in _templateItems) {
        if ([[item identifier] isEqualToString:identifier])
            return item;
    }
    if ([_delegate respondsToSelector:@selector(touchBar:makeItemForIdentifier:)]) {
        return [_delegate touchBar:self makeItemForIdentifier:identifier];
    }
    return nil;
}

@end

@implementation NSTouchBarItem

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super init];
    if (self) {
        _identifier = [identifier copy];
        _visibilityPriority = 0.0f;
    }
    return self;
}

- (id)init {
    return [self initWithIdentifier:@""];
}

- (id)initWithCoder:(NSCoder *)coder {
    NSString *ident = [coder allowsKeyedCoding] ? [coder decodeObjectForKey:@"NSTouchBarItemIdentifier"] : @"";
    self = [self initWithIdentifier:(ident ? ident : @"")];
    if (self && [coder allowsKeyedCoding]) {
        _visibilityPriority = [coder decodeFloatForKey:@"NSVisibilityPriority"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_identifier)
            [coder encodeObject:_identifier forKey:@"NSTouchBarItemIdentifier"];
        [coder encodeFloat:_visibilityPriority forKey:@"NSVisibilityPriority"];
    }
}

- (void)dealloc {
    [_identifier release];
    [_view release];
    [_viewController release];
    [_customizationLabel release];
    [super dealloc];
}

- (NSTouchBarItemIdentifier)identifier { return _identifier; }
- (NSTouchBarItemPriority)visibilityPriority { return _visibilityPriority; }
- (void)setVisibilityPriority:(NSTouchBarItemPriority)priority { _visibilityPriority = priority; }
- (NSView *)view { return _view ? _view : [_viewController view]; }
- (NSViewController *)viewController { return _viewController; }
- (NSString *)customizationLabel { return _customizationLabel; }
- (BOOL)isVisible {
    if (_view != nil && [_view window] != nil)
        return YES;
    return [objc_getAssociatedObject(self, &kTouchBarItemVisibleKey) boolValue];
}

@end

@implementation NSCustomTouchBarItem

- (void)setView:(NSView *)view {
    if (_view == view) return;
    [_view release];
    _view = [view retain];
}

- (void)setViewController:(NSViewController *)viewController {
    if (_viewController == viewController) return;
    [_viewController release];
    _viewController = [viewController retain];
}

- (void)setCustomizationLabel:(NSString *)label {
    label = [label copy];
    [_customizationLabel release];
    _customizationLabel = label;
}

@end

@implementation NSPopoverTouchBarItem

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self) {
        _popoverTouchBar = [[NSTouchBar alloc] init];
        _showsCloseButton = YES;
    }
    return self;
}

- (void)dealloc {
    [_popoverTouchBar release];
    [_collapsedRepresentation release];
    [_collapsedRepresentationImage release];
    [_collapsedRepresentationLabel release];
    [_pressAndHoldTouchBar release];
    [super dealloc];
}

- (NSTouchBar *)popoverTouchBar { return _popoverTouchBar; }
- (void)setPopoverTouchBar:(NSTouchBar *)touchBar {
    if (_popoverTouchBar == touchBar) return;
    [_popoverTouchBar release];
    _popoverTouchBar = [touchBar retain];
}

- (void)setCustomizationLabel:(NSString *)label {
    label = [label copy];
    [_customizationLabel release];
    _customizationLabel = label;
}

- (NSView *)collapsedRepresentation { return _collapsedRepresentation; }
- (void)setCollapsedRepresentation:(NSView *)view {
    if (_collapsedRepresentation == view) return;
    [_collapsedRepresentation release];
    _collapsedRepresentation = [view retain];
}

- (NSImage *)collapsedRepresentationImage { return _collapsedRepresentationImage; }
- (void)setCollapsedRepresentationImage:(NSImage *)image {
    if (_collapsedRepresentationImage == image) return;
    [_collapsedRepresentationImage release];
    _collapsedRepresentationImage = [image retain];
}

- (NSString *)collapsedRepresentationLabel { return _collapsedRepresentationLabel; }
- (void)setCollapsedRepresentationLabel:(NSString *)label {
    label = [label copy];
    [_collapsedRepresentationLabel release];
    _collapsedRepresentationLabel = label;
}

- (NSTouchBar *)pressAndHoldTouchBar { return _pressAndHoldTouchBar; }
- (void)setPressAndHoldTouchBar:(NSTouchBar *)touchBar {
    if (_pressAndHoldTouchBar == touchBar) return;
    [_pressAndHoldTouchBar release];
    _pressAndHoldTouchBar = [touchBar retain];
}

- (BOOL)showsCloseButton { return _showsCloseButton; }
- (void)setShowsCloseButton:(BOOL)flag { _showsCloseButton = flag; }

- (void)showPopover:(id)sender {
    NSTouchBar *bar = _popoverTouchBar;
    if (bar == nil)
        return;
    NSView *anchor = nil;
    if ([sender isKindOfClass:[NSView class]])
        anchor = (NSView *)sender;
    else if ([sender isKindOfClass:[NSGestureRecognizer class]])
        anchor = [(NSGestureRecognizer *)sender view];
    if (anchor == nil)
        return;
    NSPopover *popover = objc_getAssociatedObject(self, &kTouchBarPopoverKey);
    if (popover == nil) {
        NSViewController *controller = [[NSViewController alloc] init];
        NSView *contentView = [[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 240.0, 80.0)];
        NSTextField *label = [[NSTextField alloc] initWithFrame:NSMakeRect(12.0, 28.0, 216.0, 24.0)];
        [label setStringValue:@""];
        [label setEditable:NO];
        [label setBordered:NO];
        [label setDrawsBackground:NO];
        [contentView addSubview:label];
        [label release];
        [controller setView:contentView];
        [contentView release];
        popover = [[NSPopover alloc] init];
        [popover setContentViewController:controller];
        [controller release];
        [popover setBehavior:NSPopoverBehaviorTransient];
        objc_setAssociatedObject(self, &kTouchBarPopoverKey, popover, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [popover release];
    } else if ([popover isShown]) {
        return;
    }
    [popover showRelativeToRect:[anchor bounds] ofView:anchor preferredEdge:NSMaxYEdge];
    if (bar != nil)
        objc_setAssociatedObject(bar, &kTouchBarVisibleKey, [NSNumber numberWithBool:YES], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (void)dismissPopover:(id)sender {
    NSPopover *popover = objc_getAssociatedObject(self, &kTouchBarPopoverKey);
    if (popover != nil)
        [popover performClose:sender];
    objc_setAssociatedObject(self, &kTouchBarPopoverKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (_popoverTouchBar != nil)
        objc_setAssociatedObject(_popoverTouchBar, &kTouchBarVisibleKey, [NSNumber numberWithBool:NO], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (NSGestureRecognizer *)makeStandardActivatePopoverGestureRecognizer {
    return [[[NSClickGestureRecognizer alloc] initWithTarget:self action:@selector(showPopover:)] autorelease];
}

@end

static const void *kNSResponderTouchBarKey = &kNSResponderTouchBarKey;
static const void *kNSResponderTouchBarSetKey = &kNSResponderTouchBarSetKey;

@implementation NSResponder (NSTouchBarProvider)

- (NSTouchBar *)_existingTouchBar {
    return objc_getAssociatedObject(self, kNSResponderTouchBarKey);
}

- (NSTouchBar *)touchBar {
    NSTouchBar *bar = objc_getAssociatedObject(self, kNSResponderTouchBarKey);
    if (bar == nil && objc_getAssociatedObject(self, kNSResponderTouchBarSetKey) == nil) {
        bar = [self makeTouchBar];
        objc_setAssociatedObject(self, kNSResponderTouchBarSetKey, [NSNumber numberWithBool:YES],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        if (bar != nil) {
            objc_setAssociatedObject(self, kNSResponderTouchBarKey, bar,
                                     OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
    }
    return bar;
}

- (void)setTouchBar:(NSTouchBar *)touchBar {
    NSTouchBar *oldBar = objc_getAssociatedObject(self, kNSResponderTouchBarKey);
    if (oldBar != nil && oldBar != touchBar) {
        objc_setAssociatedObject(oldBar, &kTouchBarVisibleKey,
                                 [NSNumber numberWithBool:NO],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    objc_setAssociatedObject(self, kNSResponderTouchBarSetKey, [NSNumber numberWithBool:YES],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, kNSResponderTouchBarKey, touchBar,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    if (touchBar != nil) {
        objc_setAssociatedObject(touchBar, &kTouchBarVisibleKey,
                                 [NSNumber numberWithBool:YES],
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
}

- (NSTouchBar *)makeTouchBar {
    return nil;
}

@end

static const void *kNSApplicationAutoCustomizeTouchBarKey = &kNSApplicationAutoCustomizeTouchBarKey;
static char kNSApplicationTouchBarCustomizationPanelKey;

@implementation NSApplication (NSTouchBarCustomization)

- (BOOL)isAutomaticCustomizeTouchBarMenuItemEnabled {
    NSNumber *val = objc_getAssociatedObject(self, kNSApplicationAutoCustomizeTouchBarKey);
    return val ? [val boolValue] : NO;
}

- (void)setAutomaticCustomizeTouchBarMenuItemEnabled:(BOOL)flag {
    objc_setAssociatedObject(self, kNSApplicationAutoCustomizeTouchBarKey,
                             [NSNumber numberWithBool:flag], OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (void)toggleTouchBarCustomizationPalette:(id)sender {
    (void)sender;
    NSWindow *keyWindow = [self keyWindow];
    id responder = [keyWindow firstResponder];
    NSTouchBar *bar = [responder respondsToSelector:@selector(touchBar)] ? [responder touchBar] : nil;
    if (bar == nil)
        return;
    NSPanel *panel = objc_getAssociatedObject(self, &kNSApplicationTouchBarCustomizationPanelKey);
    if (panel != nil && [panel isVisible]) {
        [panel orderOut:nil];
        return;
    }
    if (panel == nil) {
        panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0.0, 0.0, 320.0, 240.0)
                                           styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
        [panel setTitle:@"Customize Touch Bar"];
        [panel setReleasedWhenClosed:NO];
        objc_setAssociatedObject(self, &kNSApplicationTouchBarCustomizationPanelKey, panel, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [panel release];
    }
    [panel center];
    [panel makeKeyAndOrderFront:nil];
}

@end

@interface _NSDefaultHapticFeedbackPerformer : NSObject <NSHapticFeedbackPerformer>
@end

@implementation _NSDefaultHapticFeedbackPerformer

- (void)performFeedbackPattern:(NSHapticFeedbackPattern)pattern
               performanceTime:(NSHapticFeedbackPerformanceTime)performanceTime {
    (void)pattern;
    (void)performanceTime;
}

@end

@implementation NSHapticFeedbackManager

+ (id<NSHapticFeedbackPerformer>)defaultPerformer {
    static _NSDefaultHapticFeedbackPerformer *sharedPerformer = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sharedPerformer = [[_NSDefaultHapticFeedbackPerformer alloc] init];
    });
    return sharedPerformer;
}

@end

@implementation NSSharingServicePickerTouchBarItem

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _enabled = YES;
        _buttonTitle = @"";
        _buttonImage = [[NSImage alloc] initWithSize:NSMakeSize(16.0, 16.0)];
    }
    return self;
}

- (void)dealloc {
    [_activityItemsConfiguration release];
    [_buttonTitle release];
    [_buttonImage release];
    [_menuFormRepresentation release];
    [super dealloc];
}

- (id<NSSharingServicePickerTouchBarItemDelegate>)delegate {
    return _delegate;
}

- (void)setDelegate:(id<NSSharingServicePickerTouchBarItemDelegate>)delegate {
    _delegate = delegate;
}

- (BOOL)isEnabled {
    return _enabled;
}

- (void)setEnabled:(BOOL)enabled {
    _enabled = enabled ? YES : NO;
}

- (id)activityItemsConfiguration {
    return _activityItemsConfiguration;
}

- (void)setActivityItemsConfiguration:(id)activityItemsConfiguration {
    if (_activityItemsConfiguration == activityItemsConfiguration)
        return;
    [_activityItemsConfiguration release];
    _activityItemsConfiguration = [activityItemsConfiguration retain];
}

- (NSString *)buttonTitle {
    return _buttonTitle ? _buttonTitle : @"";
}

- (void)setButtonTitle:(NSString *)buttonTitle {
    NSString *copied = buttonTitle ? [buttonTitle copy] : @"";
    [_buttonTitle release];
    _buttonTitle = copied;
}

- (NSImage *)buttonImage {
    return _buttonImage;
}

- (void)setButtonImage:(NSImage *)buttonImage {
    if (_buttonImage == buttonImage)
        return;
    [_buttonImage release];
    _buttonImage = [buttonImage retain];
}

- (NSMenuItem *)menuFormRepresentation {
    return _menuFormRepresentation;
}

- (void)setMenuFormRepresentation:(NSMenuItem *)menuFormRepresentation {
    if (_menuFormRepresentation == menuFormRepresentation)
        return;
    [_menuFormRepresentation release];
    _menuFormRepresentation = [menuFormRepresentation retain];
}

@end

NSTouchBarItemIdentifier const NSTouchBarItemIdentifierCandidateList =
    @"NSTouchBarItemIdentifierCandidateList";
NSImageName const NSImageNameTouchBarColorPickerFill = @"NSTouchBarColorPickerFill";
const NSSliderAccessoryWidth NSSliderAccessoryWidthDefault = 36.0;
const NSSliderAccessoryWidth NSSliderAccessoryWidthWide = 72.0;

@implementation NSGroupTouchBarItem

+ (instancetype)groupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                  items:(NSArray *)items {
    NSGroupTouchBarItem *group = [[[self alloc] initWithIdentifier:identifier] autorelease];
    if (group != nil && items != nil) {
        NSMutableArray *ids = [NSMutableArray arrayWithCapacity:[items count]];
        for (NSTouchBarItem *item in items) {
            NSTouchBarItemIdentifier itemId = [item identifier];
            if (itemId != nil) {
                [ids addObject:itemId];
            }
        }
        [[group groupTouchBar] setDefaultItemIdentifiers:ids];
        [[group groupTouchBar] setTemplateItems:[NSSet setWithArray:items]];
    }
    return group;
}

+ (instancetype)groupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                  items:(NSArray *)items
              allowedCompressionOptions:(id)allowedCompressionOptions {
    NSGroupTouchBarItem *group = [self groupItemWithIdentifier:identifier items:items];
    if (group != nil && allowedCompressionOptions != nil) {
        [group setPrioritizedCompressionOptions:[NSArray arrayWithObject:allowedCompressionOptions]];
    }
    return group;
}

+ (instancetype)alertStyleGroupItemWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    NSGroupTouchBarItem *group = [[[self alloc] initWithIdentifier:identifier] autorelease];
    if (group != nil && NSApp != nil) {
        [group setGroupUserInterfaceLayoutDirection:[NSApp userInterfaceLayoutDirection]];
    }
    return group;
}

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _groupTouchBar = [[NSTouchBar alloc] init];
        _groupUserInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionLeftToRight;
        _prefersEqualWidths = NO;
        _preferredItemWidth = -1.0;
        _prioritizedCompressionOptions = [[NSArray alloc] init];
        _customizationLabel = @"";
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        _groupTouchBar = [[NSTouchBar alloc] init];
        _groupUserInterfaceLayoutDirection = NSUserInterfaceLayoutDirectionLeftToRight;
        _prefersEqualWidths = NO;
        _preferredItemWidth = -1.0;
        _prioritizedCompressionOptions = [[NSArray alloc] init];
        if (_customizationLabel == nil) {
            _customizationLabel = @"";
        }
    }
    return self;
}

- (void)dealloc {
    [_groupTouchBar release];
    [_prioritizedCompressionOptions release];
    [super dealloc];
}

- (NSTouchBar *)groupTouchBar { return _groupTouchBar; }
- (void)setGroupTouchBar:(NSTouchBar *)touchBar {
    if (_groupTouchBar == touchBar)
        return;
    [_groupTouchBar release];
    _groupTouchBar = touchBar ? [touchBar retain] : [[NSTouchBar alloc] init];
}

- (void)setCustomizationLabel:(NSString *)label {
    NSString *copied = label ? [label copy] : @"";
    [_customizationLabel release];
    _customizationLabel = copied;
}

- (NSString *)customizationLabel {
    return _customizationLabel ? _customizationLabel : @"";
}

- (NSUserInterfaceLayoutDirection)groupUserInterfaceLayoutDirection {
    return _groupUserInterfaceLayoutDirection;
}

- (void)setGroupUserInterfaceLayoutDirection:(NSUserInterfaceLayoutDirection)direction {
    _groupUserInterfaceLayoutDirection = direction;
}

- (BOOL)prefersEqualWidths { return _prefersEqualWidths; }
- (void)setPrefersEqualWidths:(BOOL)flag { _prefersEqualWidths = flag ? YES : NO; }

- (CGFloat)preferredItemWidth { return _preferredItemWidth; }
- (void)setPreferredItemWidth:(CGFloat)width { _preferredItemWidth = width; }

- (id)effectiveCompressionOptions {
    return [_prioritizedCompressionOptions count] > 0 ? [_prioritizedCompressionOptions objectAtIndex:0] : [NSArray array];
}

- (NSArray *)prioritizedCompressionOptions {
    return _prioritizedCompressionOptions ? _prioritizedCompressionOptions : [NSArray array];
}

- (void)setPrioritizedCompressionOptions:(NSArray *)options {
    NSArray *copied = options ? [options copy] : [[NSArray alloc] init];
    [_prioritizedCompressionOptions release];
    _prioritizedCompressionOptions = copied;
}

@end

@implementation NSSliderTouchBarItem

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _slider = [[NSSlider alloc] initWithFrame:NSMakeRect(0.0, 0.0, 120.0, 30.0)];
        _view = [[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 120.0, 30.0)];
        [_view addSubview:_slider];
        _minimumSliderWidth = 64.0;
        _maximumSliderWidth = (CGFloat)FLT_MAX;
        _valueAccessoryWidth = NSSliderAccessoryWidthDefault;
        _customizationLabel = @"";
    }
    return self;
}

- (void)dealloc {
    [_slider release];
    [_label release];
    [_minimumValueAccessory release];
    [_maximumValueAccessory release];
    [super dealloc];
}

- (NSSlider *)slider { return _slider; }
- (void)setSlider:(NSSlider *)slider {
    if (_slider == slider)
        return;
    [_slider removeFromSuperview];
    [_slider release];
    _slider = slider ? [slider retain]
                     : [[NSSlider alloc] initWithFrame:NSMakeRect(0.0, 0.0, 120.0, 30.0)];
    if (_view != nil && _slider != nil) {
        [_view addSubview:_slider];
    }
}

- (double)doubleValue {
    return _slider ? [_slider doubleValue] : 0.0;
}

- (void)setDoubleValue:(double)value {
    [_slider setDoubleValue:value];
}

- (CGFloat)minimumSliderWidth { return _minimumSliderWidth; }
- (void)setMinimumSliderWidth:(CGFloat)width { _minimumSliderWidth = width; }

- (CGFloat)maximumSliderWidth { return _maximumSliderWidth; }
- (void)setMaximumSliderWidth:(CGFloat)width { _maximumSliderWidth = width; }

- (NSString *)label { return _label; }
- (void)setLabel:(NSString *)label {
    NSString *copied = [label copy];
    [_label release];
    _label = copied;
}

- (NSSliderAccessory *)minimumValueAccessory { return _minimumValueAccessory; }
- (void)setMinimumValueAccessory:(NSSliderAccessory *)accessory {
    if (_minimumValueAccessory == accessory)
        return;
    [_minimumValueAccessory release];
    _minimumValueAccessory = [accessory retain];
}

- (NSSliderAccessory *)maximumValueAccessory { return _maximumValueAccessory; }
- (void)setMaximumValueAccessory:(NSSliderAccessory *)accessory {
    if (_maximumValueAccessory == accessory)
        return;
    [_maximumValueAccessory release];
    _maximumValueAccessory = [accessory retain];
}

- (NSSliderAccessoryWidth)valueAccessoryWidth { return _valueAccessoryWidth; }
- (void)setValueAccessoryWidth:(NSSliderAccessoryWidth)width { _valueAccessoryWidth = width; }

- (id)target { return _target; }
- (void)setTarget:(id)target { _target = target; }

- (SEL)action { return _action; }
- (void)setAction:(SEL)action { _action = action; }

- (NSString *)customizationLabel {
    return _customizationLabel ? _customizationLabel : @"";
}

- (void)setCustomizationLabel:(NSString *)label {
    NSString *copied = label ? [label copy] : @"";
    [_customizationLabel release];
    _customizationLabel = copied;
}

@end

@implementation NSColorPickerTouchBarItem

+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    return [[[self alloc] initWithIdentifier:identifier] autorelease];
}

+ (instancetype)textColorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    return [[[self alloc] initWithIdentifier:identifier] autorelease];
}

+ (instancetype)strokeColorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    return [[[self alloc] initWithIdentifier:identifier] autorelease];
}

+ (instancetype)colorPickerWithIdentifier:(NSTouchBarItemIdentifier)identifier
                              buttonImage:(NSImage *)image {
    NSColorPickerTouchBarItem *item = [[[self alloc] initWithIdentifier:identifier] autorelease];
    if (item != nil) {
        [item->_buttonImage release];
        item->_buttonImage = [image retain];
    }
    return item;
}

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _color = [[NSColor blackColor] copy];
        _showsAlpha = YES;
        _enabled = YES;
        _customizationLabel = @"Color Picker";
    }
    return self;
}

- (void)dealloc {
    [_color release];
    [_allowedColorSpaces release];
    [_colorList release];
    [_buttonImage release];
    [super dealloc];
}

- (NSColor *)color {
    return _color ? _color : [NSColor blackColor];
}

- (void)setColor:(NSColor *)color {
    NSColor *copied = color ? [color copy] : [[NSColor blackColor] copy];
    [_color release];
    _color = copied;
}

- (BOOL)showsAlpha { return _showsAlpha; }
- (void)setShowsAlpha:(BOOL)showsAlpha { _showsAlpha = showsAlpha ? YES : NO; }

- (NSArray *)allowedColorSpaces { return _allowedColorSpaces; }
- (void)setAllowedColorSpaces:(NSArray *)spaces {
    if (spaces != nil && [spaces count] == 0) {
        [NSException raise:NSInvalidArgumentException
                    format:@"allowedColorSpaces cannot be empty"];
    }
    NSArray *copied = [spaces copy];
    [_allowedColorSpaces release];
    _allowedColorSpaces = copied;
}

- (NSColorList *)colorList { return _colorList; }
- (void)setColorList:(NSColorList *)colorList {
    if (_colorList == colorList)
        return;
    [_colorList release];
    _colorList = [colorList retain];
}

- (NSString *)customizationLabel {
    return _customizationLabel ? _customizationLabel : @"Color Picker";
}

- (void)setCustomizationLabel:(NSString *)label {
    NSString *copied = label ? [label copy] : @"Color Picker";
    [_customizationLabel release];
    _customizationLabel = copied;
}

- (id)target { return _target; }
- (void)setTarget:(id)target { _target = target; }

- (SEL)action { return _action; }
- (void)setAction:(SEL)action { _action = action; }

- (BOOL)isEnabled { return _enabled; }
- (void)setEnabled:(BOOL)enabled { _enabled = enabled ? YES : NO; }

@end

@implementation NSCandidateListTouchBarItem

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _collapsed = NO;
        _allowsCollapsing = YES;
        _candidateListVisible = YES;
        _allowsTextInputContextCandidates = YES;
        _candidates = [[NSArray alloc] init];
        _customizationLabel = @"";
    }
    return self;
}

- (void)dealloc {
    [_attributedStringForCandidate release];
    [_candidates release];
    [super dealloc];
}

- (NSView *)client { return _client; }
- (void)setClient:(NSView *)client { _client = client; }

- (id<NSCandidateListTouchBarItemDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSCandidateListTouchBarItemDelegate>)delegate { _delegate = delegate; }

- (BOOL)isCollapsed { return _collapsed; }
- (void)setCollapsed:(BOOL)collapsed {
    BOOL target = collapsed ? YES : NO;
    if (target && !_allowsCollapsing) {
        target = NO;
    }
    _collapsed = target;
    _candidateListVisible = !_collapsed;
}

- (BOOL)allowsCollapsing { return _allowsCollapsing; }
- (void)setAllowsCollapsing:(BOOL)allowsCollapsing {
    _allowsCollapsing = allowsCollapsing ? YES : NO;
    if (!_allowsCollapsing && _collapsed) {
        _collapsed = NO;
        _candidateListVisible = YES;
    }
}

- (BOOL)isCandidateListVisible { return _candidateListVisible; }

- (void)updateWithInsertionPointVisibility:(BOOL)isVisible {
    BOOL nextVisible = isVisible && !_collapsed;
    if (_candidateListVisible != nextVisible) {
        _candidateListVisible = nextVisible;
        if ([_delegate respondsToSelector:@selector
                       (candidateListTouchBarItem:changedCandidateListVisibility:)]) {
            [_delegate candidateListTouchBarItem:self changedCandidateListVisibility:nextVisible];
        }
    }
}

- (BOOL)allowsTextInputContextCandidates { return _allowsTextInputContextCandidates; }
- (void)setAllowsTextInputContextCandidates:(BOOL)flag {
    _allowsTextInputContextCandidates = flag ? YES : NO;
}

- (NSAttributedString * (^)(id candidate, NSInteger index))attributedStringForCandidate {
    return _attributedStringForCandidate;
}

- (void)setAttributedStringForCandidate:
    (NSAttributedString * (^)(id candidate, NSInteger index))block {
    id copied = [block copy];
    [_attributedStringForCandidate release];
    _attributedStringForCandidate = copied;
}

- (NSArray *)candidates {
    return _candidates ? _candidates : [NSArray array];
}

- (void)setCandidates:(NSArray *)candidates
     forSelectedRange:(NSRange)selectedRange
             inString:(NSString *)originalString {
    (void)selectedRange;
    (void)originalString;
    NSArray *copied = candidates ? [candidates copy] : [[NSArray alloc] init];
    [_candidates release];
    _candidates = copied;
}

- (NSString *)customizationLabel {
    return _customizationLabel ? _customizationLabel : @"";
}

- (void)setCustomizationLabel:(NSString *)label {
    NSString *copied = label ? [label copy] : @"";
    [_customizationLabel release];
    _customizationLabel = copied;
}

@end

@implementation NSView (NSCandidateListTouchBarItem)

- (NSCandidateListTouchBarItem *)candidateListTouchBarItem {
    NSCandidateListTouchBarItem *item = objc_getAssociatedObject(self, &kViewCandidateListTouchBarItemKey);
    if (item == nil) {
        item = [[NSCandidateListTouchBarItem alloc] initWithIdentifier:NSTouchBarItemIdentifierCandidateList];
        objc_setAssociatedObject(self, &kViewCandidateListTouchBarItemKey, item, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        [item release];
    }
    return item;
}

@end

/* --- NSScrubber implementation --- */

@interface NSScrubberLayout (PrivateSetter)
- (void)_setScrubber:(NSScrubber *)scrubber;
@end

@implementation NSScrubberLayoutAttributes

+ (instancetype)layoutAttributesForItemAtIndex:(NSInteger)index {
    NSScrubberLayoutAttributes *attrs = [[[self alloc] init] autorelease];
    if (attrs != nil) {
        [attrs setItemIndex:index];
    }
    return attrs;
}

- (id)init {
    self = [super init];
    if (self != nil) {
        _itemIndex = -1;
        _frame = NSZeroRect;
        _alpha = 1.0;
        _escapesFromScrollView = NO;
    }
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    NSScrubberLayoutAttributes *copy = [[[self class] allocWithZone:zone] init];
    if (copy != nil) {
        copy->_itemIndex = _itemIndex;
        copy->_frame = _frame;
        copy->_alpha = _alpha;
        copy->_escapesFromScrollView = _escapesFromScrollView;
    }
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (object == self)
        return YES;
    if (![object isKindOfClass:[NSScrubberLayoutAttributes class]])
        return NO;
    NSScrubberLayoutAttributes *other = (NSScrubberLayoutAttributes *)object;
    return _itemIndex == other->_itemIndex && NSEqualRects(_frame, other->_frame) &&
           _alpha == other->_alpha &&
           _escapesFromScrollView == other->_escapesFromScrollView;
}

- (NSUInteger)hash {
    return (NSUInteger)_itemIndex ^ (NSUInteger)_frame.origin.x ^ (NSUInteger)_frame.size.width;
}

- (NSInteger)itemIndex { return _itemIndex; }
- (void)setItemIndex:(NSInteger)itemIndex { _itemIndex = itemIndex; }

- (NSRect)frame { return _frame; }
- (void)setFrame:(NSRect)frame { _frame = frame; }

- (CGFloat)alpha { return _alpha; }
- (void)setAlpha:(CGFloat)alpha { _alpha = alpha; }

- (BOOL)escapesFromScrollView { return _escapesFromScrollView; }
- (void)setEscapesFromScrollView:(BOOL)flag {
    _escapesFromScrollView = flag ? YES : NO;
}

@end

@implementation NSScrubberLayout

+ (Class)layoutAttributesClass {
    return [NSScrubberLayoutAttributes class];
}

- (instancetype)init {
    self = [super init];
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self != nil && [coder allowsKeyedCoding]) {
        NSString *className = [coder decodeObjectForKey:@"NSScrubberLayoutClass"];
        if ([className isKindOfClass:[NSString class]] && ![className isEqualToString:NSStringFromClass([self class])]) {
            Class layoutClass = NSClassFromString(className);
            if (layoutClass != Nil && [layoutClass isSubclassOfClass:[NSScrubberLayout class]]) {
                [self release];
                return [[layoutClass alloc] init];
            }
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    // Fixed encodeWithCoder: to record the concrete layout class because subclasses need to be restored with their own layout behavior.
    if ([coder allowsKeyedCoding])
        [coder encodeObject:NSStringFromClass([self class]) forKey:@"NSScrubberLayoutClass"];
}

- (NSScrubber *)scrubber { return _scrubber; }
- (void)_setScrubber:(NSScrubber *)scrubber { _scrubber = scrubber; }

- (NSRect)visibleRect {
    return _scrubber ? [_scrubber bounds] : NSZeroRect;
}

- (void)invalidateLayout {
    [_scrubber setNeedsDisplay:YES];
}
- (void)prepareLayout {}

- (NSSize)scrubberContentSize {
    return _scrubber != nil ? [_scrubber bounds].size : NSZeroSize;
}

- (NSScrubberLayoutAttributes *)layoutAttributesForItemAtIndex:(NSInteger)index {
    (void)index;
    return nil;
}

- (NSSet *)layoutAttributesForItemsInRect:(NSRect)rect {
    NSMutableSet *result = [NSMutableSet set];
    NSInteger count = _scrubber != nil ? [_scrubber numberOfItems] : 0;
    for (NSInteger index = 0; index < count; index++) {
        NSScrubberLayoutAttributes *attributes = [self layoutAttributesForItemAtIndex:index];
        if (attributes != nil && NSIntersectsRect([attributes frame], rect))
            [result addObject:attributes];
    }
    return result;
}

- (BOOL)shouldInvalidateLayoutForSelectionChange { return NO; }
- (BOOL)shouldInvalidateLayoutForHighlightChange { return NO; }

- (BOOL)shouldInvalidateLayoutForChangeFromVisibleRect:(NSRect)fromVisibleRect
                                         toVisibleRect:(NSRect)toVisibleRect {
    (void)fromVisibleRect;
    (void)toVisibleRect;
    return NO;
}

- (BOOL)automaticallyMirrorsInRightToLeftLayout { return YES; }

@end

@implementation NSScrubberFlowLayout

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _itemSpacing = 0.0;
        _itemSize = NSMakeSize(50.0, 30.0);
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding]) {
        if ([coder containsValueForKey:@"NSScrubberFlowLayoutItemSpacing"])
            _itemSpacing = [coder decodeDoubleForKey:@"NSScrubberFlowLayoutItemSpacing"];
        if ([coder containsValueForKey:@"NSScrubberFlowLayoutItemSize"])
            _itemSize = [coder decodeSizeForKey:@"NSScrubberFlowLayoutItemSize"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeDouble:_itemSpacing forKey:@"NSScrubberFlowLayoutItemSpacing"];
        [coder encodeSize:_itemSize forKey:@"NSScrubberFlowLayoutItemSize"];
    }
}

- (CGFloat)itemSpacing { return _itemSpacing; }
- (void)setItemSpacing:(CGFloat)spacing {
    _itemSpacing = spacing;
    [self invalidateLayout];
}

- (NSSize)itemSize { return _itemSize; }
- (void)setItemSize:(NSSize)size {
    _itemSize = size;
    [self invalidateLayout];
}

- (void)invalidateLayoutForItemsAtIndexes:(NSIndexSet *)invalidItemIndexes {
    (void)invalidItemIndexes;
    [self invalidateLayout];
}

- (NSSize)_sizeForItemAtIndex:(NSInteger)index {
    NSScrubber *sc = [self scrubber];
    id del = [sc delegate];
    if ([del respondsToSelector:@selector(scrubber:layout:sizeForItemAtIndex:)]) {
        NSSize sz = [del scrubber:sc layout:self sizeForItemAtIndex:index];
        if (!NSEqualSizes(sz, NSZeroSize)) {
            return sz;
        }
    }
    return _itemSize;
}

- (NSSize)scrubberContentSize {
    NSScrubber *sc = [self scrubber];
    if (sc == nil)
        return NSZeroSize;
    NSInteger count = [sc numberOfItems];
    if (count <= 0)
        return NSZeroSize;
    CGFloat totalW = 0.0;
    CGFloat maxH = 0.0;
    for (NSInteger i = 0; i < count; i++) {
        NSSize sz = [self _sizeForItemAtIndex:i];
        totalW += sz.width;
        if (i + 1 < count) {
            totalW += _itemSpacing;
        }
        if (sz.height > maxH) {
            maxH = sz.height;
        }
    }
    return NSMakeSize(totalW, maxH);
}

- (NSScrubberLayoutAttributes *)layoutAttributesForItemAtIndex:(NSInteger)index {
    NSScrubber *sc = [self scrubber];
    if (sc == nil || index < 0 || index >= [sc numberOfItems])
        return nil;
    CGFloat x = 0.0;
    for (NSInteger i = 0; i < index; i++) {
        NSSize sz = [self _sizeForItemAtIndex:i];
        x += sz.width + _itemSpacing;
    }
    NSSize itemSz = [self _sizeForItemAtIndex:index];
    Class attrClass = [[self class] layoutAttributesClass];
    NSScrubberLayoutAttributes *attrs = [attrClass layoutAttributesForItemAtIndex:index];
    [attrs setFrame:NSMakeRect(x, 0.0, itemSz.width, itemSz.height)];
    return attrs;
}

- (NSSet *)layoutAttributesForItemsInRect:(NSRect)rect {
    NSScrubber *sc = [self scrubber];
    if (sc == nil)
        return [NSSet set];
    NSInteger count = [sc numberOfItems];
    NSMutableSet *result = [NSMutableSet set];
    CGFloat x = 0.0;
    for (NSInteger i = 0; i < count; i++) {
        NSSize sz = [self _sizeForItemAtIndex:i];
        NSRect itemFrame = NSMakeRect(x, 0.0, sz.width, sz.height);
        if (NSIntersectsRect(itemFrame, rect)) {
            Class attrClass = [[self class] layoutAttributesClass];
            NSScrubberLayoutAttributes *attrs = [attrClass layoutAttributesForItemAtIndex:i];
            [attrs setFrame:itemFrame];
            [result addObject:attrs];
        }
        x += sz.width + _itemSpacing;
    }
    return result;
}

@end

@implementation NSScrubberProportionalLayout

- (instancetype)initWithNumberOfVisibleItems:(NSInteger)numberOfVisibleItems {
    self = [super init];
    if (self != nil) {
        _numberOfVisibleItems = numberOfVisibleItems > 0 ? numberOfVisibleItems : 1;
    }
    return self;
}

- (instancetype)init {
    return [self initWithNumberOfVisibleItems:1];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding] &&
        [coder containsValueForKey:@"NSScrubberProportionalLayoutNumberOfVisibleItems"])
        _numberOfVisibleItems = [coder decodeIntegerForKey:@"NSScrubberProportionalLayoutNumberOfVisibleItems"];
    if (_numberOfVisibleItems <= 0)
        _numberOfVisibleItems = 1;
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding])
        [coder encodeInteger:_numberOfVisibleItems forKey:@"NSScrubberProportionalLayoutNumberOfVisibleItems"];
}

- (NSInteger)numberOfVisibleItems { return _numberOfVisibleItems; }
- (void)setNumberOfVisibleItems:(NSInteger)count {
    _numberOfVisibleItems = count > 0 ? count : 1;
    [self invalidateLayout];
}

@end

@implementation NSScrubberArrangedView

- (BOOL)isSelected { return _selected; }
- (void)setSelected:(BOOL)selected { _selected = selected ? YES : NO; }

- (BOOL)isHighlighted { return _highlighted; }
- (void)setHighlighted:(BOOL)highlighted { _highlighted = highlighted ? YES : NO; }

- (void)applyLayoutAttributes:(NSScrubberLayoutAttributes *)layoutAttributes {
    if (layoutAttributes != nil) {
        [self setFrame:[layoutAttributes frame]];
    }
}

@end

@implementation NSScrubberSelectionView
@end

@implementation NSScrubberItemView
@end

@implementation NSScrubberTextItemView

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        _textField = [[NSTextField alloc] initWithFrame:[self bounds]];
        [_textField setEditable:NO];
        [_textField setSelectable:NO];
        [_textField setBordered:NO];
        [_textField setDrawsBackground:NO];
        [self addSubview:_textField];
    }
    return self;
}

- (void)dealloc {
    [_textField release];
    [super dealloc];
}

- (NSTextField *)textField { return _textField; }

- (NSString *)title {
    return _textField ? [_textField stringValue] : @"";
}

- (void)setTitle:(NSString *)title {
    [_textField setStringValue:(title ? title : @"")];
}

@end

@implementation NSScrubberImageItemView

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        _imageAlignment = NSImageAlignCenter;
        _imageView = [[NSImageView alloc] initWithFrame:[self bounds]];
        [_imageView setImageAlignment:_imageAlignment];
        [self addSubview:_imageView];
    }
    return self;
}

- (void)dealloc {
    [_imageView release];
    [super dealloc];
}

- (NSImageView *)imageView { return _imageView; }

- (NSImage *)image {
    return [_imageView image];
}

- (void)setImage:(NSImage *)image {
    [_imageView setImage:image];
}

- (NSImageAlignment)imageAlignment { return _imageAlignment; }
- (void)setImageAlignment:(NSImageAlignment)alignment {
    _imageAlignment = alignment;
    [_imageView setImageAlignment:alignment];
}

@end

@interface _NSBuiltinScrubberSelectionStyle : NSScrubberSelectionStyle {
    BOOL _outline;
}
- (instancetype)initWithOutline:(BOOL)outline;
@end

@implementation _NSBuiltinScrubberSelectionStyle

- (instancetype)initWithOutline:(BOOL)outline {
    self = [super init];
    if (self != nil) {
        _outline = outline;
    }
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding])
        _outline = [coder decodeBoolForKey:@"NSScrubberSelectionStyleOutline"];
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding])
        [coder encodeBool:_outline forKey:@"NSScrubberSelectionStyleOutline"];
}

- (NSScrubberSelectionView *)makeSelectionView {
    return [[[NSScrubberSelectionView alloc] initWithFrame:NSZeroRect] autorelease];
}

@end

@implementation NSScrubberSelectionStyle

+ (NSScrubberSelectionStyle *)outlineOverlayStyle {
    static _NSBuiltinScrubberSelectionStyle *sOutline = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sOutline = [[_NSBuiltinScrubberSelectionStyle alloc] initWithOutline:YES];
    });
    return sOutline;
}

+ (NSScrubberSelectionStyle *)roundedBackgroundStyle {
    static _NSBuiltinScrubberSelectionStyle *sRounded = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{
        sRounded = [[_NSBuiltinScrubberSelectionStyle alloc] initWithOutline:NO];
    });
    return sRounded;
}

- (instancetype)init {
    self = [super init];
    return self;
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        NSString *className = [coder decodeObjectForKey:@"NSScrubberSelectionStyleClass"];
        if ([className isKindOfClass:[NSString class]] && ![className isEqualToString:NSStringFromClass([self class])]) {
            Class styleClass = NSClassFromString(className);
            if (styleClass != Nil && [styleClass isSubclassOfClass:[NSScrubberSelectionStyle class]]) {
                [self release];
                return [[styleClass alloc] init];
            }
        }
    }
    return [self init];
}

- (void)encodeWithCoder:(NSCoder *)coder {
    // Fixed encodeWithCoder: to record the concrete selection style class because custom styles otherwise decoded as the base class.
    if ([coder allowsKeyedCoding])
        [coder encodeObject:NSStringFromClass([self class]) forKey:@"NSScrubberSelectionStyleClass"];
}

- (NSScrubberSelectionView *)makeSelectionView {
    return nil;
}

@end

@implementation NSScrubber

- (void)_commonScrubberInit {
    _scrubberLayout = [[NSScrubberFlowLayout alloc] init];
    [_scrubberLayout _setScrubber:self];
    _numberOfItems = 0;
    _highlightedIndex = -1;
    _selectedIndex = -1;
    _mode = NSScrubberModeFixed;
    _itemAlignment = NSScrubberAlignmentNone;
    _continuous = NO;
    _floatsSelectionViews = NO;
    _showsArrowButtons = NO;
    _showsAdditionalContentIndicators = NO;
    _registeredClasses = [[NSMutableDictionary alloc] init];
    _registeredNibs = [[NSMutableDictionary alloc] init];
    _reuseQueue = [[NSMutableDictionary alloc] init];
    _visibleItems = [[NSMutableDictionary alloc] init];
}

- (id)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self != nil) {
        [self _commonScrubberInit];
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        [self _commonScrubberInit];
    }
    return self;
}

- (void)dealloc {
    [_scrubberLayout _setScrubber:nil];
    [_scrubberLayout release];
    [_selectionBackgroundStyle release];
    [_selectionOverlayStyle release];
    [_backgroundColor release];
    [_backgroundView release];
    [_registeredClasses release];
    [_registeredNibs release];
    [_reuseQueue release];
    [_visibleItems release];
    [super dealloc];
}

- (id<NSScrubberDataSource>)dataSource { return _dataSource; }
- (void)setDataSource:(id<NSScrubberDataSource>)dataSource {
    _dataSource = dataSource;
}

- (id<NSScrubberDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSScrubberDelegate>)delegate {
    _delegate = delegate;
}

- (NSScrubberLayout *)scrubberLayout { return _scrubberLayout; }
- (void)setScrubberLayout:(NSScrubberLayout *)layout {
    if (_scrubberLayout == layout)
        return;
    [_scrubberLayout _setScrubber:nil];
    [_scrubberLayout release];
    _scrubberLayout = layout ? [layout retain] : [[NSScrubberFlowLayout alloc] init];
    [_scrubberLayout _setScrubber:self];
    [_scrubberLayout invalidateLayout];
}

- (NSInteger)numberOfItems { return _numberOfItems; }
- (NSInteger)highlightedIndex { return _highlightedIndex; }

- (NSInteger)selectedIndex { return _selectedIndex; }
- (void)setSelectedIndex:(NSInteger)selectedIndex {
    if (selectedIndex < 0 || selectedIndex >= _numberOfItems) {
        _selectedIndex = -1;
    } else {
        _selectedIndex = selectedIndex;
    }
    for (NSNumber *key in _visibleItems) {
        NSScrubberItemView *item = [_visibleItems objectForKey:key];
        [item setSelected:([key integerValue] == _selectedIndex)];
    }
}

- (NSScrubberMode)mode { return _mode; }
- (void)setMode:(NSScrubberMode)mode { _mode = mode; }

- (NSScrubberAlignment)itemAlignment { return _itemAlignment; }
- (void)setItemAlignment:(NSScrubberAlignment)alignment { _itemAlignment = alignment; }

- (BOOL)isContinuous { return _continuous; }
- (void)setContinuous:(BOOL)continuous { _continuous = continuous ? YES : NO; }

- (BOOL)floatsSelectionViews { return _floatsSelectionViews; }
- (void)setFloatsSelectionViews:(BOOL)flag { _floatsSelectionViews = flag ? YES : NO; }

- (NSScrubberSelectionStyle *)selectionBackgroundStyle { return _selectionBackgroundStyle; }
- (void)setSelectionBackgroundStyle:(NSScrubberSelectionStyle *)style {
    if (_selectionBackgroundStyle == style)
        return;
    [_selectionBackgroundStyle release];
    _selectionBackgroundStyle = [style retain];
}

- (NSScrubberSelectionStyle *)selectionOverlayStyle { return _selectionOverlayStyle; }
- (void)setSelectionOverlayStyle:(NSScrubberSelectionStyle *)style {
    if (_selectionOverlayStyle == style)
        return;
    [_selectionOverlayStyle release];
    _selectionOverlayStyle = [style retain];
}

- (BOOL)showsArrowButtons { return _showsArrowButtons; }
- (void)setShowsArrowButtons:(BOOL)flag { _showsArrowButtons = flag ? YES : NO; }

- (BOOL)showsAdditionalContentIndicators { return _showsAdditionalContentIndicators; }
- (void)setShowsAdditionalContentIndicators:(BOOL)flag {
    _showsAdditionalContentIndicators = flag ? YES : NO;
}

- (NSColor *)backgroundColor { return _backgroundColor; }
- (void)setBackgroundColor:(NSColor *)color {
    NSColor *copied = [color copy];
    [_backgroundColor release];
    _backgroundColor = copied;
}

- (NSView *)backgroundView { return _backgroundView; }
- (void)setBackgroundView:(NSView *)view {
    if (_backgroundView == view)
        return;
    [_backgroundView removeFromSuperview];
    [_backgroundView release];
    _backgroundView = [view retain];
    if (_backgroundView != nil) {
        [_backgroundView setFrame:[self bounds]];
        [self addSubview:_backgroundView];
    }
}

- (void)reloadData {
    for (NSNumber *key in _visibleItems) {
        NSScrubberItemView *item = [_visibleItems objectForKey:key];
        [item removeFromSuperview];
    }
    [_visibleItems removeAllObjects];
    _selectedIndex = -1;
    _highlightedIndex = -1;
    if ([_dataSource respondsToSelector:@selector(numberOfItemsForScrubber:)]) {
        NSInteger count = [_dataSource numberOfItemsForScrubber:self];
        _numberOfItems = count > 0 ? count : 0;
    } else {
        _numberOfItems = 0;
    }
    [_scrubberLayout invalidateLayout];
    [_scrubberLayout prepareLayout];
    if ([_dataSource respondsToSelector:@selector(scrubber:viewForItemAtIndex:)]) {
        for (NSInteger i = 0; i < _numberOfItems; i++) {
            NSScrubberItemView *view = [_dataSource scrubber:self viewForItemAtIndex:i];
            if (view != nil) {
                NSScrubberLayoutAttributes *attrs =
                    [_scrubberLayout layoutAttributesForItemAtIndex:i];
                if (attrs != nil) {
                    [view applyLayoutAttributes:attrs];
                }
                [view setSelected:(i == _selectedIndex)];
                [self addSubview:view];
                [_visibleItems setObject:view forKey:[NSNumber numberWithInteger:i]];
            }
        }
    }
}

- (void)performSequentialBatchUpdates:(void (^)(void))updateBlock {
    if (updateBlock != nil) {
        updateBlock();
    }
    [self reloadData];
}

- (void)insertItemsAtIndexes:(NSIndexSet *)indexes {
    (void)indexes;
    [self reloadData];
}

- (void)removeItemsAtIndexes:(NSIndexSet *)indexes {
    (void)indexes;
    [self reloadData];
}

- (void)reloadItemsAtIndexes:(NSIndexSet *)indexes {
    (void)indexes;
    [self reloadData];
}

- (void)moveItemAtIndex:(NSInteger)oldIndex toIndex:(NSInteger)newIndex {
    (void)oldIndex;
    (void)newIndex;
    [self reloadData];
}

- (void)scrollItemAtIndex:(NSInteger)index toAlignment:(NSScrubberAlignment)alignment {
    if (index < 0 || index >= _numberOfItems || _scrubberLayout == nil)
        return;
    NSScrubberLayoutAttributes *attributes = [_scrubberLayout layoutAttributesForItemAtIndex:index];
    if (attributes == nil)
        return;
    NSRect bounds = [self bounds];
    NSRect frame = [attributes frame];
    NSPoint origin = bounds.origin;
    if (alignment == NSScrubberAlignmentCenter)
        origin.x = frame.origin.x - (bounds.size.width - frame.size.width) / 2.0;
    else if (alignment == NSScrubberAlignmentTrailing)
        origin.x = NSMaxX(frame) - bounds.size.width;
    else if (alignment == NSScrubberAlignmentLeading)
        origin.x = frame.origin.x;
    if (origin.x < 0.0)
        origin.x = 0.0;
    [self scrollPoint:origin];
    [self setNeedsDisplay:YES];
}

- (NSScrubberItemView *)itemViewForItemAtIndex:(NSInteger)index {
    return [_visibleItems objectForKey:[NSNumber numberWithInteger:index]];
}

- (void)registerClass:(Class)itemViewClass
    forItemIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier {
    if (itemIdentifier == nil)
        return;
    if (itemViewClass == nil) {
        [_registeredClasses removeObjectForKey:itemIdentifier];
        return;
    }
    if (![itemViewClass isSubclassOfClass:[NSScrubberItemView class]]) {
        [NSException raise:NSInvalidArgumentException
                    format:@"Registered class must be a subclass of NSScrubberItemView"];
    }
    [_registeredClasses setObject:itemViewClass forKey:itemIdentifier];
}

- (void)registerNib:(NSNib *)nib
  forItemIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier {
    if (itemIdentifier == nil)
        return;
    if (nib == nil) {
        [_registeredNibs removeObjectForKey:itemIdentifier];
        return;
    }
    [_registeredNibs setObject:nib forKey:itemIdentifier];
}

- (NSScrubberItemView *)makeItemWithIdentifier:(NSUserInterfaceItemIdentifier)itemIdentifier
                                         owner:(id)owner {
    if (itemIdentifier == nil)
        return nil;
    NSMutableArray *bucket = [_reuseQueue objectForKey:itemIdentifier];
    if (bucket != nil && [bucket count] > 0) {
        NSScrubberItemView *reused = [[[bucket lastObject] retain] autorelease];
        [bucket removeLastObject];
        [reused setSelected:NO];
        [reused setHighlighted:NO];
        return reused;
    }
    Class cls = [_registeredClasses objectForKey:itemIdentifier];
    if (cls != nil) {
        return [[[cls alloc] initWithFrame:NSZeroRect] autorelease];
    }
    NSNib *nib = [_registeredNibs objectForKey:itemIdentifier];
    if (nib != nil) {
        NSArray *topLevel = nil;
        if ([nib instantiateWithOwner:owner topLevelObjects:&topLevel]) {
            for (id obj in topLevel) {
                if ([obj isKindOfClass:[NSScrubberItemView class]]) {
                    return obj;
                }
            }
        }
    }
    return nil;
}

@end
