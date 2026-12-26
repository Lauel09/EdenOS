/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSStepperTouchBarItem implementation. */
#import "NSStepperTouchBarItem.h"

@implementation NSStepperTouchBarItem {
    NSFormatter *_formatter;
    void (^_drawingHandler)(NSRect r, double v);
    double _minValue;
    double _maxValue;
    double _increment;
    double _value;
    id _target;
    SEL _action;
    NSString *_customizationLabel;
}

- (instancetype)initWithIdentifier:(NSTouchBarItemIdentifier)identifier {
    self = [super initWithIdentifier:identifier];
    if (self != nil) {
        _minValue = 0.0;
        _maxValue = 59.0;
        _increment = 1.0;
        _value = 0.0;
        _formatter = [[NSNumberFormatter alloc] init];
        _customizationLabel = [@"" copy];
    }
    return self;
}

- (void)dealloc {
    [_formatter release];
    [_drawingHandler release];
    [_customizationLabel release];
    [super dealloc];
}

+ (instancetype)stepperTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                         formatter:(NSFormatter *)formatter {
    NSStepperTouchBarItem *item = [[self alloc] initWithIdentifier:identifier];
    if (formatter != nil) {
        [item->_formatter release];
        item->_formatter = [formatter retain];
    }
    return [item autorelease];
}

+ (instancetype)stepperTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                    drawingHandler:(void (^)(NSRect rect, double value))drawingHandler {
    NSStepperTouchBarItem *item = [[self alloc] initWithIdentifier:identifier];
    item->_drawingHandler = [drawingHandler copy];
    return [item autorelease];
}

- (NSFormatter *)formatter {
    return _formatter;
}

- (double)maxValue {
    return _maxValue;
}

- (void)setMaxValue:(double)maxValue {
    _maxValue = maxValue;
    if (_value > _maxValue)
        _value = _maxValue;
}

- (double)minValue {
    return _minValue;
}

- (void)setMinValue:(double)minValue {
    _minValue = minValue;
    if (_value < _minValue)
        _value = _minValue;
}

- (double)increment {
    return _increment;
}

- (void)setIncrement:(double)increment {
    _increment = increment;
}

- (double)value {
    return _value;
}

- (void)setValue:(double)value {
    if (value < _minValue)
        value = _minValue;
    if (value > _maxValue)
        value = _maxValue;
    _value = value;
}

- (id)target {
    return _target;
}

- (void)setTarget:(id)target {
    _target = target;
}

- (SEL)action {
    return _action;
}

- (void)setAction:(SEL)action {
    _action = action;
}

- (NSString *)customizationLabel {
    return _customizationLabel;
}

- (void)setCustomizationLabel:(NSString *)customizationLabel {
    NSString *copy = [customizationLabel copy] ?: [@"" copy];
    [_customizationLabel release];
    _customizationLabel = copy;
}

@end
