/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextContentStorage — attributed-string TextKit 2 content manager. */
#ifndef EDEN_NS_TEXT_CONTENT_STORAGE_H
#define EDEN_NS_TEXT_CONTENT_STORAGE_H

#import <Foundation/Foundation.h>
#import "NSTextContentManager.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextParagraph;

@interface NSTextContentStorage : NSTextContentManager

@property (nullable, copy) NSAttributedString *attributedString;

- (nullable NSAttributedString *)attributedStringForTextElement:(NSTextElement *)textElement;
- (nullable NSTextElement *)textParagraphForLocation:(id<NSTextLocation>)location;
- (nullable id<NSTextLocation>)locationFromLocation:(id<NSTextLocation>)location
                                          withOffset:(NSInteger)offset;
- (NSInteger)offsetFromLocation:(id<NSTextLocation>)from
                     toLocation:(id<NSTextLocation>)to;

@end

@interface NSTextContentStorageLocation : NSObject <NSTextLocation>
@property (readonly) NSInteger offset;
+ (instancetype)locationWithOffset:(NSInteger)offset;
@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_CONTENT_STORAGE_H */
