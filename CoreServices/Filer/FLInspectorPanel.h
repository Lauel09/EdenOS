// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLInspectorPanel.h -- Floating Get Info (Cmd+I) inspector panel for Filer.app.

#import <Cocoa/Cocoa.h>
#import "FLFileModel.h"

@interface FLInspectorPanel : NSObject

@property (nonatomic, readonly, strong) NSPanel *panel;
@property (nonatomic, readonly, strong, nullable) FLFileItem *currentItem;

- (void)inspectItem:(FLFileItem *)item relativeToWindow:(nullable NSWindow *)parentWindow;
- (void)closePanel;
- (BOOL)isVisible;
- (void)applyTheme;

@end
