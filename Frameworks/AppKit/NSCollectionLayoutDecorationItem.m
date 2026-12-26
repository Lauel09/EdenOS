/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionLayoutDecorationItem implementation. */
#import "NSCollectionLayoutDecorationItem.h"

@implementation NSCollectionLayoutDecorationItem

+ (instancetype)backgroundDecorationItemWithElementKind:(NSString *)elementKind {
    NSCollectionLayoutDecorationItem *item = [[self alloc] init];
    NSCollectionLayoutSize *defaultSize = [NSCollectionLayoutSize
        sizeWithWidthDimension:[NSCollectionLayoutDimension fractionalWidthDimension:1.0]
               heightDimension:[NSCollectionLayoutDimension fractionalHeightDimension:1.0]];
    item->_layoutSize = [defaultSize copy];
    item->_contentInsets = NSDirectionalEdgeInsetsZero;
    item->_edgeSpacing = nil;
    item->_supplementaryItems = [[NSArray alloc] init];
    item->_elementKind = [elementKind copy];
    item->_zIndex = 0;
    return [item autorelease];
}

- (void)dealloc {
    [_elementKind release];
    [super dealloc];
}

- (NSString *)elementKind {
    return _elementKind;
}

- (NSCollectionLayoutItem *)item {
    return self;
}

- (NSCollectionLayoutDecorationItem *)decorationItem {
    return self;
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutDecorationItem *copy =
        [[[self class] allocWithZone:zone] init];
    copy->_layoutSize = [_layoutSize copyWithZone:zone];
    copy->_contentInsets = _contentInsets;
    copy->_edgeSpacing = [_edgeSpacing copyWithZone:zone];
    copy->_supplementaryItems = [_supplementaryItems copyWithZone:zone];
    copy->_elementKind = [_elementKind copyWithZone:zone];
    copy->_zIndex = _zIndex;
    return copy;
}

- (BOOL)isEqual:(id)object {
    if (![super isEqual:object])
        return NO;
    NSCollectionLayoutDecorationItem *other = (NSCollectionLayoutDecorationItem *)object;
    return _zIndex == other->_zIndex &&
           (_elementKind == other->_elementKind ||
            [_elementKind isEqual:other->_elementKind]);
}

@end
