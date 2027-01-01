/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#import "SIHardwareModel.h"

NS_ASSUME_NONNULL_BEGIN

@interface SIMainWindowController
    : NSWindowController <NSWindowDelegate, NSSplitViewDelegate, NSOutlineViewDataSource,
                          NSOutlineViewDelegate>
@property (nonatomic, assign, readonly) CGFloat zoomScale;
- (instancetype)initWithModel:(SIHardwareModel *)model;
- (void)refreshInformation;
- (void)refreshAppearance;
- (void)selectNodeWithIdentifier:(NSString *)identifier;
- (nullable SISidebarNode *)selectedNode;
- (NSString *)renderedDetailPlainText;
- (IBAction)zoomIn:(nullable id)sender;
- (IBAction)zoomOut:(nullable id)sender;
- (IBAction)resetZoom:(nullable id)sender;
@end

NS_ASSUME_NONNULL_END
