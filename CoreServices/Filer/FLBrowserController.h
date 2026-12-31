// SPDX-License-Identifier: GPL-3.0-only
// Additional permission: LICENSES/EdenOS-app-exception.txt
// FLBrowserController.h -- Main Filer window controller (sidebar, toolbar, list/grid views, path/status bar).

#import <Cocoa/Cocoa.h>
#import "FLFileModel.h"

typedef NS_ENUM(NSInteger, FLViewMode) {
    FLViewModeList = 0,
    FLViewModeGrid = 1,
};

@interface FLBrowserController
    : NSObject <NSWindowDelegate, NSSplitViewDelegate, NSTableViewDataSource, NSTableViewDelegate>

@property (nonatomic, readonly, strong) NSWindow *window;
@property (nonatomic, readonly, copy) NSString *currentPath;
@property (nonatomic, readonly, assign) FLViewMode viewMode;
@property (nonatomic, readonly, strong) NSArray<FLFileItem *> *displayedItems;
@property (nonatomic, copy, nullable) void (^onWindowWillClose)(FLBrowserController *controller);

- (instancetype)initWithInitialPath:(nullable NSString *)initialPath;
- (void)showWindow;
- (void)showWindowCascadedFromWindow:(nullable NSWindow *)prevWindow;

- (void)navigateToPath:(NSString *)path pushHistory:(BOOL)pushHistory;
- (void)goBack:(nullable id)sender;
- (void)goForward:(nullable id)sender;
- (void)goEnclosingFolder:(nullable id)sender;
- (void)setViewMode:(FLViewMode)mode;
- (void)setSearchQuery:(NSString *)query;
- (void)focusSearchField:(nullable id)sender;

- (void)reloadDirectory;
- (void)applyThemeWithDarkMode:(BOOL)dark;

/* File actions */
- (void)newFolder:(nullable id)sender;
- (void)openSelectedItem:(nullable id)sender;
- (NSMenu *)buildOpenWithSubmenuForItem:(nullable FLFileItem *)item;
- (void)openWithApplicationMenuItem:(NSMenuItem *)sender;
- (void)openWithOtherApplication:(nullable id)sender;
- (void)showGetInfo:(nullable id)sender;
- (void)closeGetInfo:(nullable id)sender;
- (void)renameSelectedItem:(nullable id)sender;
- (void)duplicateSelectedItem:(nullable id)sender;
- (void)copySelectedItem:(nullable id)sender;
- (void)cutSelectedItem:(nullable id)sender;
- (void)pasteItems:(nullable id)sender;
- (void)moveSelectedItems:(nullable id)sender;
- (void)moveSelectedToTrash:(nullable id)sender;
- (void)emptyTrash:(nullable id)sender;
- (void)selectAllItems:(nullable id)sender;

/* Responder & layout inspection helpers */
- (BOOL)isSearchFieldFirstResponder;
- (BOOL)performTextEditAction:(SEL)action sender:(nullable id)sender;
- (NSRect)currentWorkArea;
- (NSRect)clampedStandardFrame;
- (NSRect)toolbarItemCountRect;
- (NSRect)viewModeControlFrame;
- (NSInteger)tableRowCount;
- (NSInteger)selectedTableRow;
- (NSArray<NSTableColumn *> *)tableColumns;
- (BOOL)hasVisibleTableHeader;
- (BOOL)selectNextRowAndScroll;
- (CGFloat)listScrollOriginY;
- (void)scrollListByDeltaY:(CGFloat)deltaY;
- (NSRect)gridLabelRectForName:(NSString *)name tileBounds:(NSRect)tileBounds;
- (NSColor *)selectedRowTextColorForFocused:(BOOL)focused darkMode:(BOOL)dark primary:(BOOL)primary;
- (CGFloat)sidebarWidth;
- (NSRect)rightPaneFrame;
- (NSUInteger)synchronousFlushCount;
- (BOOL)viewModeControlAcceptsFirstMouse;
- (BOOL)toolbarControlsAcceptFirstMouse;
- (nullable NSString *)sidebarSelectedPath;
- (nullable NSString *)toolbarFolderTitle;
- (nullable NSString *)pathBarCurrentPath;
- (BOOL)simulateSidebarClickForPath:(NSString *)path;

@end
