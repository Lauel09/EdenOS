/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSTouchBar.h>
#import <AppKit/NSClickGestureRecognizer.h>
#import <AppKit/NSImage.h>
#import <AppKit/NSView.h>
#import <AppKit/NSViewController.h>
#import <AppKit/NSResponder.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSMenuItem.h>
#import <dispatch/dispatch.h>
#import <objc/runtime.h>

NSTouchBarItemIdentifier const NSTouchBarItemIdentifierCharacterPicker = @"NSTouchBarItemIdentifierCharacterPicker";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFixedSpaceLarge = @"NSTouchBarItemIdentifierFixedSpaceLarge";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFixedSpaceSmall = @"NSTouchBarItemIdentifierFixedSpaceSmall";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierFlexibleSpace   = @"NSTouchBarItemIdentifierFlexibleSpace";
NSTouchBarItemIdentifier const NSTouchBarItemIdentifierOtherItemsProxy = @"NSTouchBarItemIdentifierOtherItemsProxy";

@implementation NSTouchBar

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
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        if (_defaultItemIdentifiers)
            [coder encodeObject:_defaultItemIdentifiers forKey:@"NSDefaultItemIdentifiers"];
        if (_customizationIdentifier)
            [coder encodeObject:_customizationIdentifier forKey:@"NSCustomizationIdentifier"];
    }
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

- (BOOL)isVisible { return NO; }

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
- (BOOL)isVisible { return NO; }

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

- (void)showPopover:(id)sender { (void)sender; }
- (void)dismissPopover:(id)sender { (void)sender; }

- (NSGestureRecognizer *)makeStandardActivatePopoverGestureRecognizer {
    return [[[NSClickGestureRecognizer alloc] initWithTarget:self action:@selector(showPopover:)] autorelease];
}

@end

static const void *kNSResponderTouchBarKey = &kNSResponderTouchBarKey;
static const void *kNSResponderTouchBarSetKey = &kNSResponderTouchBarSetKey;

@implementation NSResponder (NSTouchBarProvider)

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
    objc_setAssociatedObject(self, kNSResponderTouchBarSetKey, [NSNumber numberWithBool:YES],
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    objc_setAssociatedObject(self, kNSResponderTouchBarKey, touchBar,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (NSTouchBar *)makeTouchBar {
    return nil;
}

@end

static const void *kNSApplicationAutoCustomizeTouchBarKey = &kNSApplicationAutoCustomizeTouchBarKey;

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
