/* SPDX-License-Identifier: MPL-2.0 */
#import <Cocoa/Cocoa.h>

@interface SSPaneDescriptor : NSObject
@property (nonatomic, copy) NSString *identifier;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, copy) NSString *iconGlyph;
@property (nonatomic, strong) NSColor *iconTint;
@property (nonatomic, strong) NSArray<NSString *> *keywords;
@property (nonatomic, assign) Class controllerClass;
@end

@interface SSAppController : NSObject <NSApplicationDelegate, NSWindowDelegate, NSSplitViewDelegate>

@property (nonatomic, copy) NSString *initialPaneIdentifier;
@property (nonatomic, assign) BOOL smokeTestMode;

- (BOOL)selectPaneByNameOrURL:(NSString *)paneOrURL;
- (NSArray<SSPaneDescriptor *> *)filteredPanesForQuery:(NSString *)query;
- (NSString *)activePaneIdentifier;
- (NSWindow *)mainWindow;
- (CGFloat)sidebarWidth;
- (NSArray<NSView *> *)sidebarRowViews;
- (NSString *)paneIdentifierForSidebarRowView:(NSView *)rowView;
- (NSView *)hitTestWindowPoint:(NSPoint)windowPoint;
- (BOOL)verifySidebarRowHitTesting;
- (int)runSmokeTestSync;

@end
