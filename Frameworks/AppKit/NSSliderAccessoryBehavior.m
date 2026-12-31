/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSliderAccessoryBehavior implementation. */
#import "NSSliderAccessoryBehavior.h"

typedef NS_ENUM(NSInteger, EdenSliderAccessoryBehaviorKind) {
    EdenSliderAccessoryBehaviorAutomatic = 0,
    EdenSliderAccessoryBehaviorValueStep = 1,
    EdenSliderAccessoryBehaviorValueReset = 2,
    EdenSliderAccessoryBehaviorTargetAction = 3,
    EdenSliderAccessoryBehaviorHandler = 4,
};

@interface NSSliderAccessoryBehavior ()
- (instancetype)initWithTarget:(id)target action:(SEL)action;
- (instancetype)initWithHandler:(void (^)(NSSliderAccessory *))handler;
@end

@implementation NSSliderAccessoryBehavior {
    EdenSliderAccessoryBehaviorKind _kind;
    id _target;
    SEL _action;
    void (^_handler)(NSSliderAccessory *);
}

+ (instancetype)_behaviorWithKind:(EdenSliderAccessoryBehaviorKind)kind {
    NSSliderAccessoryBehavior *behavior = [[self alloc] init];
    behavior->_kind = kind;
    return [behavior autorelease];
}

+ (instancetype)automaticBehavior {
    return [self _behaviorWithKind:EdenSliderAccessoryBehaviorAutomatic];
}

+ (instancetype)valueStepBehavior {
    return [self _behaviorWithKind:EdenSliderAccessoryBehaviorValueStep];
}

+ (instancetype)valueResetBehavior {
    return [self _behaviorWithKind:EdenSliderAccessoryBehaviorValueReset];
}

+ (instancetype)behaviorWithTarget:(id)target action:(SEL)action {
    NSSliderAccessoryBehavior *behavior =
        [[self alloc] initWithTarget:target action:action];
    return [behavior autorelease];
}

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super init];
    if (self != nil) {
        _kind = EdenSliderAccessoryBehaviorTargetAction;
        _target = target;
        _action = action;
    }
    return self;
}

+ (instancetype)behaviorWithHandler:(void (^)(NSSliderAccessory *))handler {
    NSSliderAccessoryBehavior *behavior = [[self alloc] initWithHandler:handler];
    return [behavior autorelease];
}

- (instancetype)initWithHandler:(void (^)(NSSliderAccessory *))handler {
    self = [super init];
    if (self != nil) {
        _kind = EdenSliderAccessoryBehaviorHandler;
        _handler = [handler copy];
    }
    return self;
}

- (void)dealloc {
    [_handler release];
    [super dealloc];
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super init];
    if (self != nil) {
        _kind = EdenSliderAccessoryBehaviorAutomatic;
        if ([coder allowsKeyedCoding]) {
            _kind = (EdenSliderAccessoryBehaviorKind)[coder decodeIntegerForKey:@"NSSliderAccessoryBehaviorKind"];
            _target = [coder decodeObjectForKey:@"NSSliderAccessoryBehaviorTarget"];
            NSString *actionName = [coder decodeObjectForKey:@"NSSliderAccessoryBehaviorAction"];
            if (actionName != nil)
                _action = NSSelectorFromString(actionName);
        } else {
            int kind = 0;
            [coder decodeValueOfObjCType:@encode(int) at:&kind];
            _kind = (EdenSliderAccessoryBehaviorKind)kind;
            _target = [coder decodeObject];
            NSString *actionName = [coder decodeObject];
            if (actionName != nil)
                _action = NSSelectorFromString(actionName);
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    // Fixed encodeWithCoder: to archive behavior kind, target and action because all non-default behaviors were decoded as automatic.
    if (coder == nil)
        return;
    NSString *actionName = _action != NULL ? NSStringFromSelector(_action) : nil;
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:(NSInteger)_kind forKey:@"NSSliderAccessoryBehaviorKind"];
        if (_target != nil)
            [coder encodeConditionalObject:_target forKey:@"NSSliderAccessoryBehaviorTarget"];
        if (actionName != nil)
            [coder encodeObject:actionName forKey:@"NSSliderAccessoryBehaviorAction"];
    } else {
        int kind = (int)_kind;
        [coder encodeValueOfObjCType:@encode(int) at:&kind];
        if (_target != nil)
            [coder encodeConditionalObject:_target];
        if (actionName != nil)
            [coder encodeObject:actionName];
    }
}

- (BOOL)repeatsOnLongPressForAccessory:(NSSliderAccessory *)accessory {
    (void)accessory;
    return _kind == EdenSliderAccessoryBehaviorValueStep;
}

- (void)handleAction:(NSSliderAccessory *)accessory {
    if (_kind == EdenSliderAccessoryBehaviorHandler) {
        if (_handler != nil)
            _handler(accessory);
        return;
    }
    if (_kind == EdenSliderAccessoryBehaviorTargetAction && _target != nil &&
        _action != NULL) {
        IMP implementation = [_target methodForSelector:_action];
        if (implementation != NULL) {
            ((void (*)(id, SEL, id))implementation)(_target, _action, accessory);
        }
    }
}

- (id)copyWithZone:(NSZone *)zone {
    NSSliderAccessoryBehavior *copy = [[[self class] alloc] init];
    copy->_kind = _kind;
    copy->_target = _target;
    copy->_action = _action;
    copy->_handler = [_handler copy];
    return copy;
}

@end
