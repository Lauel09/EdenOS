/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextViewportLayoutController — viewport layout driver. */
#ifndef EDEN_NS_TEXT_VIEWPORT_LAYOUT_CONTROLLER_H
#define EDEN_NS_TEXT_VIEWPORT_LAYOUT_CONTROLLER_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextLayoutManager, NSTextLayoutFragment, NSTextViewportLayoutController;

@protocol NSTextViewportLayoutControllerDelegate <NSObject>
- (CGRect)viewportBoundsForTextViewportLayoutController:(NSTextViewportLayoutController *)textViewportLayoutController;
- (void)textViewportLayoutController:(NSTextViewportLayoutController *)textViewportLayoutController
    configureRenderingSurfaceForTextLayoutFragment:(NSTextLayoutFragment *)textLayoutFragment;
@optional
- (void)textViewportLayoutControllerWillLayout:(NSTextViewportLayoutController *)textViewportLayoutController;
- (void)textViewportLayoutControllerDidLayout:(NSTextViewportLayoutController *)textViewportLayoutController;
@end

@interface NSTextViewportLayoutController : NSObject

- (instancetype)initWithTextLayoutManager:(NSTextLayoutManager *)textLayoutManager;

@property (nullable, weak) id<NSTextViewportLayoutControllerDelegate> delegate;
@property (readonly, weak, nullable) NSTextLayoutManager *textLayoutManager;
@property (readonly) CGRect viewportBounds;
@property (readonly, nullable) NSTextRange *viewportRange;

- (void)layoutViewport;
- (CGFloat)relocateViewportToTextLocation:(id<NSTextLocation>)textLocation;
- (void)adjustViewportByVerticalOffset:(CGFloat)verticalOffset;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_VIEWPORT_LAYOUT_CONTROLLER_H */
