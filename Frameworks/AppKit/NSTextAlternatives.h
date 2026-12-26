/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextAlternatives — primary spelling with autocorrection alternatives. */
#ifndef EDEN_NS_TEXT_ALTERNATIVES_H
#define EDEN_NS_TEXT_ALTERNATIVES_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSTextAlternatives : NSObject

- (instancetype)initWithPrimaryString:(NSString *)primaryString
                   alternativeStrings:(NSArray<NSString *> *)alternativeStrings;

@property (readonly, copy) NSString *primaryString;
@property (readonly, copy) NSArray<NSString *> *alternativeStrings;
@property (readonly, getter=isLowConfidence) BOOL lowConfidence;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_ALTERNATIVES_H */
