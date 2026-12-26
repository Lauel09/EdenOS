/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSColorSampler — screen color sampling session. */
#ifndef EDEN_NS_COLOR_SAMPLER_H
#define EDEN_NS_COLOR_SAMPLER_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class NSColor;

@interface NSColorSampler : NSObject

- (void)showSamplerWithSelectionHandler:
    (void (^)(NSColor * _Nullable selectedColor))selectionHandler;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_COLOR_SAMPLER_H */
