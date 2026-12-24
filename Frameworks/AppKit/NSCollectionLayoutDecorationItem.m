/* SPDX-License-Identifier: MPL-2.0 */
/* NSCollectionLayoutDecorationItem implementation. */
#import "NSCollectionLayoutDecorationItem.h"

@implementation NSCollectionLayoutDecorationItem

+ (instancetype)backgroundDecorationItemWithElementKind:(NSString *)elementKind {
    NSCollectionLayoutDecorationItem *item = [[self alloc] init];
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

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionLayoutDecorationItem *copy =
        [[[self class] alloc] init];
    copy->_elementKind = [_elementKind copyWithZone:zone];
    copy->_zIndex = _zIndex;
    copy.contentInsets = self.contentInsets;
    return [copy autorelease];
}

@end
