/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextElement — base class for TextKit 2 content elements. */
#ifndef EDEN_NS_TEXT_ELEMENT_H
#define EDEN_NS_TEXT_ELEMENT_H

#import <Foundation/Foundation.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextContentManager, NSTextElement;

@interface NSTextElement : NSObject

- (instancetype)initWithTextContentManager:(nullable NSTextContentManager *)textContentManager;

@property (nullable, weak) NSTextContentManager *textContentManager;
@property (nullable, strong) NSTextRange *elementRange;
@property (readonly, copy) NSArray<NSTextElement *> *childElements;
@property (readonly, weak, nullable) NSTextElement *parentElement;
@property (readonly) BOOL isRepresentedElement;
@property unsigned char coalescingType;

@end

@interface NSTextParagraph : NSTextElement

- (instancetype)initWithAttributedString:(nullable NSAttributedString *)attributedString;

@property (strong, readonly, nullable) NSAttributedString *attributedString;
@property (nullable, strong, readonly) NSTextRange *paragraphContentRange;
@property (nullable, strong, readonly) NSTextRange *paragraphSeparatorRange;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_ELEMENT_H */
