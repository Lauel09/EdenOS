/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomChooserSearchPredicate implementation. */
#import "NSAccessibilityCustomChooserSearchPredicate.h"

@implementation NSAccessibilityCustomChooserSearchPredicate {
    NSAccessibilityCustomChooserItemResult *_currentItem;
    NSAccessibilityCustomChooserSearchDirection _searchDirection;
    NSString *_filterText;
}

- (void)dealloc {
    [_currentItem release];
    [_filterText release];
    [super dealloc];
}

- (NSAccessibilityCustomChooserItemResult *)currentItem {
    return _currentItem;
}

- (void)setCurrentItem:(NSAccessibilityCustomChooserItemResult *)currentItem {
    if (_currentItem != currentItem) {
        [_currentItem release];
        _currentItem = [currentItem retain];
    }
}

- (NSAccessibilityCustomChooserSearchDirection)searchDirection {
    return _searchDirection;
}

- (void)setSearchDirection:
    (NSAccessibilityCustomChooserSearchDirection)searchDirection {
    _searchDirection = searchDirection;
}

- (NSString *)filterText {
    return _filterText;
}

- (void)setFilterText:(NSString *)filterText {
    NSString *copy = [filterText copy];
    [_filterText release];
    _filterText = copy;
}

@end
