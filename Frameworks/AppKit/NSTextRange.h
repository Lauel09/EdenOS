/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextRange — half-open range between two abstract text locations. */
#ifndef EDEN_NS_TEXT_RANGE_H
#define EDEN_NS_TEXT_RANGE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@protocol NSTextLocation <NSObject>
- (NSComparisonResult)compare:(id<NSTextLocation>)location;
@end

@interface NSTextRange : NSObject {
    id<NSTextLocation> _location;
    id<NSTextLocation> _endLocation;
}

- (nullable instancetype)initWithLocation:(id<NSTextLocation>)location
                              endLocation:(nullable id<NSTextLocation>)endLocation;
- (instancetype)initWithLocation:(id<NSTextLocation>)location;

@property (readonly, getter=isEmpty) BOOL empty;
@property (readonly) id<NSTextLocation> location;
@property (readonly) id<NSTextLocation> endLocation;

- (BOOL)isEqualToTextRange:(NSTextRange *)textRange;
- (BOOL)containsLocation:(id<NSTextLocation>)location;
- (BOOL)containsRange:(NSTextRange *)textRange;
- (BOOL)intersectsWithTextRange:(NSTextRange *)textRange;
- (nullable NSTextRange *)textRangeByFormingUnionWithTextRange:(NSTextRange *)textRange;
- (nullable NSTextRange *)textRangeByIntersectingWithTextRange:(NSTextRange *)textRange;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_RANGE_H */
