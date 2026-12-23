/* SPDX-License-Identifier: MPL-2.0 */

#import "NSNibAuxiliaryActionConnector.h"
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSString.h>
#import <objc/message.h>

@interface NSObject (NSNibAuxiliaryActionTargetSetter)
- (void)setTarget:(id)target;
@end

@implementation NSNibAuxiliaryActionConnector

- (instancetype)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        if ([coder allowsKeyedCoding]) {
            _trigger = [[coder decodeObjectForKey:@"NSTrigger"] copy];
        } else {
            _trigger = [[coder decodeObject] copy];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeObject:_trigger forKey:@"NSTrigger"];
    } else {
        [coder encodeObject:_trigger];
    }
}

- (void)dealloc {
    [_trigger release];
    [super dealloc];
}

- (NSString *)trigger {
    return _trigger;
}

- (void)setTrigger:(NSString *)trigger {
    NSString *copied = [trigger copy];
    [_trigger release];
    _trigger = copied;
}

- (void)establishConnection {
    id source = [self source];
    id destination = [self destination];
    NSString *label = [self label];
    NSString *trigger = [self trigger];

    if (source == nil) {
        return;
    }

    SEL actionSel =
        (label != nil && [label length] > 0) ? NSSelectorFromString(label) : NULL;
    if (destination != nil && actionSel != NULL &&
        ![destination respondsToSelector:actionSel]) {
        [(id)source setTarget:destination];
        return;
    }

    [(id)source setTarget:destination];

    if (trigger == nil) {
        return;
    }

    NSString *first = [[trigger substringToIndex:1] uppercaseString];
    NSString *rest = [trigger substringFromIndex:1];
    NSString *setterName = [NSString stringWithFormat:@"set%@%@:", first, rest];
    SEL setterSel = NSSelectorFromString(setterName);

    if (setterSel != NULL && [source respondsToSelector:setterSel]) {
        ((void (*)(id, SEL, SEL))objc_msgSend)(source, setterSel, actionSel);
    }
}

@end
