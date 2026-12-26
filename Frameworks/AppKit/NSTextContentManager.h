/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextContentManager — owner of text content elements and layout managers. */
#ifndef EDEN_NS_TEXT_CONTENT_MANAGER_H
#define EDEN_NS_TEXT_CONTENT_MANAGER_H

#import <Foundation/Foundation.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextLayoutManager, NSTextElement, NSTextContentManager;

@protocol NSTextContentManagerDelegate <NSObject>
@optional
- (nullable NSTextElement *)textContentManager:(NSTextContentManager *)textContentManager
                             textElementAtLocation:(id<NSTextLocation>)location;
- (BOOL)textContentManager:(NSTextContentManager *)textContentManager
    shouldEnumerateTextElement:(NSTextElement *)textElement
                       options:(NSInteger)options;
@end

@interface NSTextContentManager : NSObject

@property (nullable, weak) id<NSTextContentManagerDelegate> delegate;
@property (readonly, copy) NSArray<NSTextLayoutManager *> *textLayoutManagers;
@property (nullable, strong) NSTextLayoutManager *primaryTextLayoutManager;
@property (readonly) BOOL hasEditingTransaction;
@property BOOL automaticallySynchronizesTextLayoutManagers;
@property BOOL automaticallySynchronizesToBackingStore;
@property (readonly, nullable) NSTextRange *documentRange;

- (void)addTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (void)removeTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;
- (void)performEditingTransactionUsingBlock:(void (^)(void))transaction;
- (nullable NSArray<NSTextElement *> *)textElementsForRange:(NSTextRange *)range;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_CONTENT_MANAGER_H */
