/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewUpdateItem implementation. */
#import "NSCollectionViewUpdateItem.h"

@implementation NSCollectionViewUpdateItem {
    NSIndexPath *_initialIndexPath;
    NSIndexPath *_finalIndexPath;
    NSCollectionUpdateAction _updateAction;
}

- (instancetype)initWithOldIndexPath:(NSIndexPath *)oldIndexPath
                        newIndexPath:(NSIndexPath *)newIndexPath {
    self = [super init];
    if (self != nil) {
        _initialIndexPath = [oldIndexPath retain];
        _finalIndexPath = [newIndexPath retain];
        /* Measured on the host: this initializer leaves updateAction at Move. */
        _updateAction = NSCollectionUpdateActionMove;
    }
    return self;
}

- (void)dealloc {
    [_initialIndexPath release];
    [_finalIndexPath release];
    [super dealloc];
}

- (NSIndexPath *)indexPathBeforeUpdate {
    return _initialIndexPath;
}

- (NSIndexPath *)indexPathAfterUpdate {
    return _finalIndexPath;
}

- (NSCollectionUpdateAction)updateAction {
    return _updateAction;
}

- (id)copyWithZone:(NSZone *)zone {
    NSCollectionViewUpdateItem *copy =
        [[[self class] allocWithZone:zone] initWithOldIndexPath:_initialIndexPath
                                                  newIndexPath:_finalIndexPath];
    return copy;
}

@end
