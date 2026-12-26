/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomRotor implementation. */
#import "NSAccessibilityCustomRotor.h"

static NSString *EdenDefaultLabelForRotorType(NSAccessibilityCustomRotorType type) {
    switch (type) {
    case NSAccessibilityCustomRotorTypeCustom:
        return @"Custom";
    case NSAccessibilityCustomRotorTypeAny:
        return nil;
    case NSAccessibilityCustomRotorTypeAnnotation:
        return @"Annotation";
    case NSAccessibilityCustomRotorTypeBoldText:
        return @"Bold Text";
    case NSAccessibilityCustomRotorTypeHeading:
        return @"Heading";
    case NSAccessibilityCustomRotorTypeHeadingLevel1:
        return @"Heading 1";
    case NSAccessibilityCustomRotorTypeHeadingLevel2:
        return @"Heading 2";
    case NSAccessibilityCustomRotorTypeHeadingLevel3:
        return @"Heading 3";
    case NSAccessibilityCustomRotorTypeHeadingLevel4:
        return @"Heading 4";
    case NSAccessibilityCustomRotorTypeHeadingLevel5:
        return @"Heading 5";
    case NSAccessibilityCustomRotorTypeHeadingLevel6:
        return @"Heading 6";
    case NSAccessibilityCustomRotorTypeImage:
        return @"Image";
    case NSAccessibilityCustomRotorTypeItalicText:
        return @"Italic Text";
    case NSAccessibilityCustomRotorTypeLandmark:
        return @"Landmark";
    case NSAccessibilityCustomRotorTypeLink:
        return @"Link";
    case NSAccessibilityCustomRotorTypeList:
        return @"List";
    case NSAccessibilityCustomRotorTypeMisspelledWord:
        return @"Misspelled";
    case NSAccessibilityCustomRotorTypeTable:
        return @"Table";
    case NSAccessibilityCustomRotorTypeTextField:
        return @"Text Field";
    case NSAccessibilityCustomRotorTypeUnderlinedText:
        return @"Underline Text";
    case NSAccessibilityCustomRotorTypeVisitedLink:
        return @"Visited Link";
    default:
        return nil;
    }
}

@implementation NSAccessibilityCustomRotor {
    NSAccessibilityCustomRotorType _type;
    NSString *_label;
    id<NSAccessibilityCustomRotorItemSearchDelegate> _itemSearchDelegate;
    id<NSAccessibilityElementLoading> _itemLoadingDelegate;
}

- (instancetype)init {
    return [self initWithRotorType:NSAccessibilityCustomRotorTypeCustom
                itemSearchDelegate:nil];
}

- (instancetype)initWithLabel:(NSString *)label
           itemSearchDelegate:
               (id<NSAccessibilityCustomRotorItemSearchDelegate>)itemSearchDelegate {
    self = [super init];
    if (self != nil) {
        _type = NSAccessibilityCustomRotorTypeCustom;
        _label = [label copy];
        _itemSearchDelegate = itemSearchDelegate;
    }
    return self;
}

- (instancetype)initWithRotorType:(NSAccessibilityCustomRotorType)rotorType
               itemSearchDelegate:
                   (id<NSAccessibilityCustomRotorItemSearchDelegate>)
                       itemSearchDelegate {
    self = [super init];
    if (self != nil) {
        _type = rotorType;
        _label = [EdenDefaultLabelForRotorType(rotorType) copy];
        _itemSearchDelegate = itemSearchDelegate;
    }
    return self;
}

- (void)dealloc {
    [_label release];
    [super dealloc];
}

- (NSAccessibilityCustomRotorType)type {
    return _type;
}

- (void)setType:(NSAccessibilityCustomRotorType)type {
    _type = type;
}

- (NSString *)label {
    return _label;
}

- (void)setLabel:(NSString *)label {
    NSString *copy = [label copy];
    [_label release];
    _label = copy;
}

- (id<NSAccessibilityCustomRotorItemSearchDelegate>)itemSearchDelegate {
    return _itemSearchDelegate;
}

- (void)setItemSearchDelegate:
    (id<NSAccessibilityCustomRotorItemSearchDelegate>)itemSearchDelegate {
    _itemSearchDelegate = itemSearchDelegate;
}

- (id<NSAccessibilityElementLoading>)itemLoadingDelegate {
    return _itemLoadingDelegate;
}

- (void)setItemLoadingDelegate:
    (id<NSAccessibilityElementLoading>)itemLoadingDelegate {
    _itemLoadingDelegate = itemLoadingDelegate;
}

@end
