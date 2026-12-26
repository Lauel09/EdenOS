/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomChooserItemResult implementation. */
#import "NSAccessibilityCustomChooserItemResult.h"

@implementation NSAccessibilityCustomChooserItemResult {
    id _targetElement;
    NSValue *_targetRange;
    NSString *_descriptionOverride;
}

- (instancetype)initWithTargetElement:(id)targetElement
                          targetRange:(NSValue *)targetRange {
    self = [super init];
    if (self != nil) {
        _targetElement = targetElement;
        _targetRange = [targetRange retain];
    }
    return self;
}

- (void)dealloc {
    [_targetRange release];
    [_descriptionOverride release];
    [super dealloc];
}

- (id)targetElement {
    return _targetElement;
}

- (void)setTargetElement:(id)targetElement {
    _targetElement = targetElement;
}

- (NSValue *)targetRange {
    return _targetRange;
}

- (void)setTargetRange:(NSValue *)targetRange {
    if (_targetRange != targetRange) {
        [_targetRange release];
        _targetRange = [targetRange retain];
    }
}

- (NSString *)descriptionOverride {
    return _descriptionOverride;
}

- (void)setDescriptionOverride:(NSString *)descriptionOverride {
    NSString *copy = [descriptionOverride copy];
    [_descriptionOverride release];
    _descriptionOverride = copy;
}

@end
