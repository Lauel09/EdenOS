/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextSelection — one or more text ranges with granularity and affinity. */
#ifndef EDEN_NS_TEXT_SELECTION_H
#define EDEN_NS_TEXT_SELECTION_H

#import <Foundation/Foundation.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, NSTextSelectionGranularity) {
    NSTextSelectionGranularityCharacter = 0,
    NSTextSelectionGranularityWord = 1,
    NSTextSelectionGranularityParagraph = 2,
    NSTextSelectionGranularityLine = 3,
    NSTextSelectionGranularitySentence = 4,
};

typedef NS_ENUM(NSInteger, NSTextSelectionAffinity) {
    NSTextSelectionAffinityUpstream = 0,
    NSTextSelectionAffinityDownstream = 1,
};

@interface NSTextSelection : NSObject {
    NSArray<NSTextRange *> *_textRanges;
    NSTextSelectionGranularity _granularity;
    NSTextSelectionAffinity _affinity;
    BOOL _transient;
    BOOL _logical;
    double _anchorPositionOffset;
    id<NSTextLocation> _selectionAnchorLocation;
    id<NSTextLocation> _secondarySelectionLocation;
    NSDictionary *_typingAttributes;
}

- (instancetype)initWithRanges:(NSArray<NSTextRange *> *)textRanges
                      affinity:(NSTextSelectionAffinity)affinity
                   granularity:(NSTextSelectionGranularity)granularity;
- (instancetype)initWithRange:(NSTextRange *)range
                     affinity:(NSTextSelectionAffinity)affinity
                  granularity:(NSTextSelectionGranularity)granularity;
- (instancetype)initWithLocation:(id<NSTextLocation>)location
                        affinity:(NSTextSelectionAffinity)affinity;

@property (readonly, copy) NSArray<NSTextRange *> *textRanges;
@property (readonly) NSTextSelectionGranularity granularity;
@property (readonly) NSTextSelectionAffinity affinity;
@property (getter=isTransient) BOOL transient;
@property (getter=isLogical) BOOL logical;
@property double anchorPositionOffset;
@property (nullable, strong) id<NSTextLocation> selectionAnchorLocation;
@property (nullable, strong) id<NSTextLocation> secondarySelectionLocation;
@property (nullable, copy) NSDictionary *typingAttributes;

- (NSTextSelection *)textSelectionWithTextRanges:(NSArray<NSTextRange *> *)textRanges;
- (BOOL)isEqualToTextSelection:(NSTextSelection *)textSelection;
- (BOOL)containsLocation:(id<NSTextLocation>)location;
- (nullable NSTextRange *)textRangeContainingLocation:(id<NSTextLocation>)location;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_SELECTION_H */
