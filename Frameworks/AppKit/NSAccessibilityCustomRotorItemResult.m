/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomRotorItemResult implementation. */
#import "NSAccessibilityCustomRotorItemResult.h"

@implementation NSAccessibilityCustomRotorItemResult {
    id<NSAccessibilityElement> _targetElement;
    id<NSSecureCoding> _itemLoadingToken;
    NSRange _targetRange;
    NSString *_customLabel;
}

- (instancetype)initWithTargetElement:
    (id<NSAccessibilityElement>)targetElement {
    self = [super init];
    if (self != nil) {
        _targetElement = targetElement;
        _targetRange = NSMakeRange(NSNotFound, 0);
    }
    return self;
}

- (instancetype)initWithItemLoadingToken:(id<NSSecureCoding>)itemLoadingToken
                             customLabel:(NSString *)customLabel {
    self = [super init];
    if (self != nil) {
        _itemLoadingToken = [(id)itemLoadingToken retain];
        _customLabel = [customLabel copy];
        _targetRange = NSMakeRange(NSNotFound, 0);
    }
    return self;
}

- (void)dealloc {
    [(id)_itemLoadingToken release];
    [_customLabel release];
    [super dealloc];
}

- (id<NSAccessibilityElement>)targetElement {
    return _targetElement;
}

- (id<NSSecureCoding>)itemLoadingToken {
    return _itemLoadingToken;
}

- (NSRange)targetRange {
    return _targetRange;
}

- (void)setTargetRange:(NSRange)targetRange {
    _targetRange = targetRange;
}

- (NSString *)customLabel {
    return _customLabel;
}

- (void)setCustomLabel:(NSString *)customLabel {
    NSString *copy = [customLabel copy];
    [_customLabel release];
    _customLabel = copy;
}

@end
