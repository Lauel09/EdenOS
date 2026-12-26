/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextAttachmentViewProvider — view provider for a text attachment. */
#ifndef EDEN_NS_TEXT_ATTACHMENT_VIEW_PROVIDER_H
#define EDEN_NS_TEXT_ATTACHMENT_VIEW_PROVIDER_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextAttachment, NSView, NSTextLayoutManager, NSTextContainer;

@interface NSTextAttachmentViewProvider : NSObject

- (instancetype)initWithTextAttachment:(nullable NSTextAttachment *)textAttachment
                            parentView:(nullable NSView *)parentView
                     textLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager
                              location:(nullable id<NSTextLocation>)location;

@property (nullable, readonly, weak) NSTextAttachment *textAttachment;
@property (nullable, readonly, weak) NSTextLayoutManager *textLayoutManager;
@property (nullable, strong) id<NSTextLocation> location;
@property (nullable, strong) NSView *view;
@property BOOL tracksTextAttachmentViewBounds;

- (void)loadView;
- (CGRect)attachmentBoundsForAttributes:(NSDictionary *)attributes
                               location:(id<NSTextLocation>)location
                          textContainer:(nullable NSTextContainer *)textContainer
                   proposedLineFragment:(CGRect)proposedLineFragment
                               position:(CGPoint)position;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_ATTACHMENT_VIEW_PROVIDER_H */
