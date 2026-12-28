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
- (instancetype)initWithModel:(SIHardwareModel *)model;
- (void)refreshInformation;
- (void)refreshAppearance;
- (void)selectNodeWithIdentifier:(NSString *)identifier;
- (nullable SISidebarNode *)selectedNode;
- (NSString *)renderedDetailPlainText;
@end

NS_ASSUME_NONNULL_END
