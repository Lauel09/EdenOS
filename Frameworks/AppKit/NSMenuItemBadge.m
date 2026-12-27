/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMenuItemBadge implementation. */
#import "NSMenuItemBadge.h"
#import <AppKit/NSMenuItem.h>
#import <objc/runtime.h>

/* NSMenuItem's badge and userKeyEquivalent properties are implemented here as a
 * category while NSMenuItem.m is being reworked on another track. Firefox sets
 * badge (to nil or an NSMenuItemBadge) and reads userKeyEquivalent while
 * creating and validating its native menus. */
@interface NSMenuItem (EdenMenuItemBadge)
- (NSMenuItemBadge *)badge;
- (void)setBadge:(NSMenuItemBadge *)badge;
- (NSString *)userKeyEquivalent;
@end

static const char kEdenNSMenuItemBadgeKey = 0;

@implementation NSMenuItem (EdenMenuItemBadge)

- (NSMenuItemBadge *)badge {
    return objc_getAssociatedObject(self, &kEdenNSMenuItemBadgeKey);
}

- (void)setBadge:(NSMenuItemBadge *)badge {
    objc_setAssociatedObject(self, &kEdenNSMenuItemBadgeKey, badge,
                             OBJC_ASSOCIATION_COPY_NONATOMIC);
}

- (NSString *)userKeyEquivalent {
    /* macOS reports the user's System Settings override here, which is empty
     * unless one has been assigned; the developer key equivalent is separate. */
    return @"";
}

@end

@implementation NSMenuItemBadge {
    NSInteger _itemCount;
    NSMenuItemBadgeType _type;
    NSString *_customStringValue;
}

- (instancetype)initWithCount:(NSInteger)itemCount {
    return [self initWithCount:itemCount type:NSMenuItemBadgeTypeNone];
}

- (instancetype)initWithCount:(NSInteger)itemCount type:(NSMenuItemBadgeType)type {
    self = [super init];
    if (self != nil) {
        _itemCount = itemCount;
        _type = type;
    }
    return self;
}

- (instancetype)initWithString:(NSString *)string {
    self = [super init];
    if (self != nil) {
        _itemCount = 0;
        _type = NSMenuItemBadgeTypeNone;
        _customStringValue = [string copy];
    }
    return self;
}

- (void)dealloc {
    [_customStringValue release];
    [super dealloc];
}

+ (instancetype)updatesWithCount:(NSInteger)itemCount {
    return [[[self alloc] initWithCount:itemCount
                                   type:NSMenuItemBadgeTypeUpdates] autorelease];
}

+ (instancetype)newItemsWithCount:(NSInteger)itemCount {
    return [[[self alloc] initWithCount:itemCount
                                   type:NSMenuItemBadgeTypeNewItems] autorelease];
}

+ (instancetype)alertsWithCount:(NSInteger)itemCount {
    return [[[self alloc] initWithCount:itemCount
                                   type:NSMenuItemBadgeTypeAlerts] autorelease];
}

- (NSInteger)itemCount {
    return _itemCount;
}

- (NSMenuItemBadgeType)type {
    return _type;
}

- (NSString *)stringValue {
    if (_customStringValue != nil)
        return _customStringValue;
    if (_itemCount == 0)
        return nil;
    switch (_type) {
    case NSMenuItemBadgeTypeUpdates:
        return _itemCount == 1 ? @"1 update"
                               : [NSString stringWithFormat:@"%ld updates", (long)_itemCount];
    case NSMenuItemBadgeTypeNewItems:
        return _itemCount == 1 ? @"1 new"
                               : [NSString stringWithFormat:@"%ld new", (long)_itemCount];
    case NSMenuItemBadgeTypeAlerts:
        return _itemCount == 1 ? @"1 alert"
                               : [NSString stringWithFormat:@"%ld alerts", (long)_itemCount];
    case NSMenuItemBadgeTypeNone:
    default:
        return [NSString stringWithFormat:@"%ld", (long)_itemCount];
    }
}

- (BOOL)isEmpty {
    return _customStringValue.length == 0 && _itemCount == 0;
}

- (id)copyWithZone:(NSZone *)zone {
    NSMenuItemBadge *copy = [[[self class] alloc] initWithCount:_itemCount type:_type];
    if (_customStringValue != nil) {
        [copy->_customStringValue release];
        copy->_customStringValue = [_customStringValue copy];
    }
    return copy;
}

@end
