/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextListElement — list item or grouping in TextKit 2 content. */
#ifndef EDEN_NS_TEXT_LIST_ELEMENT_H
#define EDEN_NS_TEXT_LIST_ELEMENT_H

#import <Foundation/Foundation.h>
#import "NSTextElement.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextList, NSTextListElement;

@interface NSTextListElement : NSTextParagraph

+ (instancetype)textListElementWithContents:(NSAttributedString *)contents
                           markerAttributes:(nullable NSDictionary *)markerAttributes
                                   textList:(NSTextList *)textList
                              childElements:(nullable NSArray<NSTextListElement *> *)children;
+ (nullable instancetype)textListElementWithChildElements:(NSArray<NSTextListElement *> *)children
                                                 textList:(NSTextList *)textList
                                             nestingLevel:(NSInteger)nestingLevel;
- (instancetype)initWithParentElement:(nullable NSTextListElement *)parent
                             textList:(NSTextList *)textList
                             contents:(nullable NSAttributedString *)contents
                     markerAttributes:(nullable NSDictionary *)markerAttributes
                        childElements:(nullable NSArray<NSTextListElement *> *)children;

@property (readonly, strong) NSTextList *textList;
@property (readonly, nullable, strong) NSAttributedString *contents;
@property (readonly, nullable, copy) NSDictionary *markerAttributes;
@property (readonly, nullable, copy) NSArray<NSTextListElement *> *childElements;
@property (nullable, weak) NSTextListElement *parentElement;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_LIST_ELEMENT_H */
