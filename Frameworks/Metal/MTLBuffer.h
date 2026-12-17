/*
 * MTLBuffer.h - Metal linear memory buffer protocol
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Metal/MTLResource.h>

@protocol MTLBuffer <MTLResource>
@property (readonly) NSUInteger length;
- (void *)contents;
- (void)didModifyRange:(NSRange)range;
@end
