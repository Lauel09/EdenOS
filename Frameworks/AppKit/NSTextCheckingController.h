/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextCheckingController — bridge between a text client and spell checking. */
#ifndef EDEN_NS_TEXT_CHECKING_CONTROLLER_H
#define EDEN_NS_TEXT_CHECKING_CONTROLLER_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSTextCheckingController : NSObject

- (instancetype)initWithClient:(id)client;

@property (readonly, weak) id client;
@property NSInteger spellCheckerDocumentTag;
@property (readonly, copy) NSArray<NSString *> *validAnnotations;

- (void)didChangeTextInRange:(NSRange)range;
- (void)didChangeText;
- (void)didChangeSelectedRange;
- (void)invalidate;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_CHECKING_CONTROLLER_H */
