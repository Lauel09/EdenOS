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
/* P8-DIFF-3 spatial grid placement (fixed; icons never move). */
@property (nonatomic, assign) NSInteger groupIndex; /* band, 0..3 */
@property (nonatomic, assign) NSInteger iconKind;   /* SSIconKind */
@end

@interface SSAppController : NSObject <NSApplicationDelegate, NSWindowDelegate>

@property (nonatomic, copy) NSString *initialPaneIdentifier;
@property (nonatomic, assign) BOOL smokeTestMode;

- (BOOL)selectPaneByNameOrURL:(NSString *)paneOrURL;
- (NSArray<SSPaneDescriptor *> *)filteredPanesForQuery:(NSString *)query;
- (NSString *)bestMatchPaneIdentifierForQuery:(NSString *)query;
- (NSString *)activePaneIdentifier; /* nil while the grid is showing */
- (NSWindow *)mainWindow;
- (NSArray<NSView *> *)gridTileViews; /* reading order across the four bands */
- (NSString *)paneIdentifierForTileView:(NSView *)tileView;
- (NSView *)hitTestWindowPoint:(NSPoint)windowPoint;
- (BOOL)verifyGridIconHitTesting;
- (void)showAllPages;
- (void)navigateBack;
- (void)navigateForward;
- (void)focusSearchField;
- (CGFloat)windowContentHeightForCurrentState;
- (int)runSmokeTestSync;

@end
