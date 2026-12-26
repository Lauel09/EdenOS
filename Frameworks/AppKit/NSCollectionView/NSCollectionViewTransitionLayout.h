/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSCollectionViewTransitionLayout — interactive layout transition. */
#ifndef EDEN_NS_COLLECTION_VIEW_TRANSITION_LAYOUT_H
#define EDEN_NS_COLLECTION_VIEW_TRANSITION_LAYOUT_H

#import <AppKit/NSCollectionViewLayout.h>

NS_ASSUME_NONNULL_BEGIN

typedef NSString *NSCollectionViewTransitionLayoutAnimatedKey;

@interface NSCollectionViewTransitionLayout : NSCollectionViewLayout

@property CGFloat transitionProgress;
@property (readonly, strong) NSCollectionViewLayout *currentLayout;
@property (readonly, strong) NSCollectionViewLayout *nextLayout;

- (instancetype)initWithCurrentLayout:(NSCollectionViewLayout *)currentLayout
                           nextLayout:(NSCollectionViewLayout *)newLayout;

- (void)updateValue:(CGFloat)value forAnimatedKey:(NSString *)key;
- (CGFloat)valueForAnimatedKey:(NSString *)key;

- (NSCollectionViewLayoutAttributes *)interpolatedLayoutAttributesFromLayoutAttributes:
                                                  (nullable NSCollectionViewLayoutAttributes *)fromAttributes
                                                                toLayoutAttributes:
                                                  (nullable NSCollectionViewLayoutAttributes *)toAttributes
                                                                          progress:(CGFloat)progress;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_COLLECTION_VIEW_TRANSITION_LAYOUT_H */
