/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomRotorSearchParameters implementation. */
#import "NSAccessibilityCustomRotorSearchParameters.h"

@implementation NSAccessibilityCustomRotorSearchParameters {
    NSAccessibilityCustomRotorItemResult *_currentItem;
    NSAccessibilityCustomRotorSearchDirection _searchDirection;
    NSString *_filterString;
}

- (void)dealloc {
    [_currentItem release];
    [_filterString release];
    [super dealloc];
}

- (NSAccessibilityCustomRotorItemResult *)currentItem {
    return _currentItem;
}

- (void)setCurrentItem:(NSAccessibilityCustomRotorItemResult *)currentItem {
    if (_currentItem != currentItem) {
        [_currentItem release];
        _currentItem = [currentItem retain];
    }
}

- (NSAccessibilityCustomRotorSearchDirection)searchDirection {
    return _searchDirection;
}

- (void)setSearchDirection:(NSAccessibilityCustomRotorSearchDirection)searchDirection {
    _searchDirection = searchDirection;
}

- (NSString *)filterString {
    return _filterString;
}

- (void)setFilterString:(NSString *)filterString {
    NSString *copy = [filterString copy];
    [_filterString release];
    _filterString = copy;
}

@end
