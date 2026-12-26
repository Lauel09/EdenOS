/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLineFragment — one laid-out line of attributed text. */
#ifndef EDEN_NS_TEXT_LINE_FRAGMENT_H
#define EDEN_NS_TEXT_LINE_FRAGMENT_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

NS_ASSUME_NONNULL_BEGIN

@class NSTextLayoutFragment;

@interface NSTextLineFragment : NSObject

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString
                                   range:(NSRange)range;
- (instancetype)initWithString:(NSString *)string
                    attributes:(nullable NSDictionary *)attributes
                         range:(NSRange)range;

@property (readonly, strong, nullable) NSAttributedString *attributedString;
@property (readonly) NSRange characterRange;
@property (readonly) CGRect typographicBounds;
@property (readonly) CGPoint glyphOrigin;

- (CGPoint)locationForCharacterAtIndex:(NSInteger)index;
- (NSInteger)characterIndexForPoint:(CGPoint)point;
- (CGFloat)fractionOfDistanceThroughGlyphForPoint:(CGPoint)point;
- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context;

@property double padding;
@property (getter=isExtra) BOOL extra;
@property (nullable, weak) NSTextLayoutFragment *textLayoutFragment;

- (void)setGlyphOrigin:(CGPoint)glyphOrigin;
- (void)setTypographicBounds:(CGRect)typographicBounds;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_LINE_FRAGMENT_H */
