/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
#import <Cocoa/Cocoa.h>

#include <eden/HarmonyMetrics.h>
#include <mach/mach.h>
#include <math.h>
#include <notify.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#import "PLIdlePolicy.h"
#import "PLMetrics.h"
#import "PLThemeAndViews.h"

static const CGFloat kPLDefaultW = 800.0;
static const CGFloat kPLDefaultH = 600.0;
static const CGFloat kPLMinW = 640.0;
static const CGFloat kPLMinH = 420.0;
static const CGFloat kPLToolbarH = 58.0;
static const CGFloat kPLHeaderH = 22.0;
static const CGFloat kPLRowH = 18.0;
static const CGFloat kPLBottomH = 115.0;

typedef NS_ENUM(NSInteger, PLProcessFilter) {
    PLFilterMyProcesses = 0,
    PLFilterAllProcesses = 1,
    PLFilterSystemProcesses = 2,
};

typedef struct {
    const char *ident;
    const char *title;
    CGFloat width;
    CGFloat minWidth;
    BOOL rightAlign;
    BOOL defaultDesc;
} PLColSpec;

/* Master catalog of all process columns backed by real kernel/sysmond metrics */
static const PLColSpec kAllProcessCols[] = {
    {"name", "Process Name", 280.0, 120.0, NO, NO},
    {"cpu", "% CPU", 74.0, 56.0, YES, YES},
    {"cputime", "CPU Time", 84.0, 62.0, YES, YES},
    {"threads", "Threads", 68.0, 52.0, YES, YES},
    {"ports", "Ports", 64.0, 48.0, YES, YES},
    {"idlewkups", "Idle Wake Ups", 104.0, 74.0, YES, YES},
    {"intwkups", "Interrupt Wake Ups", 124.0, 84.0, YES, YES},
    {"mem", "Memory", 96.0, 68.0, YES, YES},
    {"realmem", "Real Memory", 96.0, 68.0, YES, YES},
    {"privmem", "Private Memory", 106.0, 76.0, YES, YES},
    {"sharedmem", "Shared Memory", 106.0, 76.0, YES, YES},
    {"compmem", "Compressed Memory", 128.0, 88.0, YES, YES},
    {"purgemem", "Purgeable Memory", 120.0, 84.0, YES, YES},
    {"kind", "Kind", 100.0, 64.0, NO, NO},
    {"diskread", "Bytes Read", 106.0, 76.0, YES, YES},
    {"diskwrite", "Bytes Written", 106.0, 76.0, YES, YES},
    {"pid", "PID", 60.0, 48.0, YES, NO},
    {"user", "User", 96.0, 60.0, NO, NO},
};
static const NSUInteger kAllProcessColCount = sizeof(kAllProcessCols) / sizeof(kAllProcessCols[0]);

static const PLColSpec kNetCols[] = {
    {"ifname", "Interface", 250.0, 96.0, NO, NO},
    {"pktin", "Packets In", 124.0, 78.0, YES, YES},
    {"pktout", "Packets Out", 124.0, 78.0, YES, YES},
    {"bytesin", "Data Received", 140.0, 88.0, YES, YES},
    {"bytesout", "Data Sent", 140.0, 88.0, YES, YES},
};
static const NSUInteger kNetColCount = sizeof(kNetCols) / sizeof(kNetCols[0]);

static const PLColSpec *PLFindColSpec(NSString *ident, PLTabIndex tab) {
    if (!ident) return NULL;
    const char *cstr = ident.UTF8String;
    if (tab == PLTabNetwork) {
        for (NSUInteger i = 0; i < kNetColCount; i++) {
            if (strcmp(kNetCols[i].ident, cstr) == 0) return &kNetCols[i];
        }
        return NULL;
    }
    for (NSUInteger i = 0; i < kAllProcessColCount; i++) {
        if (strcmp(kAllProcessCols[i].ident, cstr) == 0) return &kAllProcessCols[i];
    }
    return NULL;
}

static NSArray<NSString *> *PLDefaultColumnsForTab(PLTabIndex tab) {
    switch (tab) {
    case PLTabMemory:
        return @[ @"name", @"mem", @"threads", @"ports", @"pid", @"user" ];
    case PLTabEnergy:
        return @[ @"name", @"cputime", @"idlewkups", @"intwkups", @"cpu", @"pid", @"user" ];
    case PLTabDisk:
        return @[ @"name", @"diskread", @"diskwrite", @"pid", @"user" ];
    case PLTabNetwork:
        return @[ @"ifname", @"pktin", @"pktout", @"bytesin", @"bytesout" ];
    case PLTabCPU:
    default:
        return @[ @"name", @"cpu", @"cputime", @"threads", @"idlewkups", @"pid", @"user" ];
    }
}

static NSString *PLDefaultSortKeyForTab(PLTabIndex tab) {
    switch (tab) {
    case PLTabMemory:  return @"mem";
    case PLTabEnergy:  return @"idlewkups";
    case PLTabDisk:    return @"diskread";
    case PLTabNetwork: return @"bytesin";
    case PLTabCPU:
    default:           return @"cpu";
    }
}

static uint64_t PLCurrentRSSBytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) !=
        KERN_SUCCESS) {
        return 0;
    }
    return (uint64_t)info.resident_size;
}

static double PLRelativeLuminance(NSColor *color) {
    if (!color) return 0.0;
    NSColor *rgb = [color colorUsingColorSpaceName:NSCalibratedRGBColorSpace] ?: color;
    CGFloat r = 0, g = 0, b = 0, a = 1;
    [rgb getRed:&r green:&g blue:&b alpha:&a];
    double rl = (r <= 0.03928) ? (r / 12.92) : pow((r + 0.055) / 1.055, 2.4);
    double gl = (g <= 0.03928) ? (g / 12.92) : pow((g + 0.055) / 1.055, 2.4);
    double bl = (b <= 0.03928) ? (b / 12.92) : pow((b + 0.055) / 1.055, 2.4);
    return 0.2126 * rl + 0.7152 * gl + 0.0722 * bl;
}

static double PLContrastRatio(NSColor *c1, NSColor *c2) {
    double l1 = PLRelativeLuminance(c1);
    double l2 = PLRelativeLuminance(c2);
    double hi = (l1 > l2) ? l1 : l2;
    double lo = (l1 > l2) ? l2 : l1;
    return (hi + 0.05) / (lo + 0.05);
}

@interface PLAppController
    : NSObject <NSApplicationDelegate, NSWindowDelegate, NSTableViewDataSource, NSTableViewDelegate,
                NSSearchFieldDelegate> {
    int _harmonyNotifyToken;
    atomic_bool _themeRefreshPending;
    pl_idle_state_t _idleState;
    NSString *_sortKeyByTab[5];
    BOOL _sortAscByTab[5];
    NSMutableArray<NSString *> *_visibleColsByTab[5];
    NSMutableDictionary<NSString *, NSNumber *> *_savedWidthsByTab[5];
    BOOL _userResizedTab[5];
    BOOL _suppressColumnResizeSave;
    pl_overview_visual_key_t _lastSummaryKey;
}
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) PLToolbarView *toolbarView;
@property (nonatomic, strong) PLToolbarButton *quitButton;
@property (nonatomic, strong) PLToolbarButton *infoButton;
@property (nonatomic, strong) PLToolbarButton *actionsButton;
@property (nonatomic, strong) PLTabBarControl *tabBar;
@property (nonatomic, strong) PLSearchField *searchField;
@property (nonatomic, strong) NSScrollView *scrollView;
@property (nonatomic, strong) PLTableView *tableView;
@property (nonatomic, strong) PLSummaryPanelView *summaryView;

@property (nonatomic, strong) NSMutableDictionary<NSNumber *, PLInspectorWindowController *> *inspectorsByPID;
@property (nonatomic, strong) PLCPUHistoryWindowController *cpuHistoryController;

@property (nonatomic, strong) PLMetricsCollector *collector;
@property (nonatomic, strong) PLSystemSnapshot *latestSnapshot;
@property (nonatomic, strong) PLTheme *theme;
@property (nonatomic, strong) NSTimer *refreshTimer;
@property (nonatomic, assign) NSTimeInterval refreshInterval;

@property (nonatomic, assign) PLTabIndex activeTab;
@property (nonatomic, assign) PLProcessFilter processFilter;
@property (nonatomic, assign) BOOL forcedAppearance;
@property (nonatomic, assign) BOOL forcedDark;
@property (nonatomic, assign) BOOL forcedInactive;
@property (nonatomic, assign) BOOL launchMinSize;
@property (nonatomic, assign) NSInteger initialSelectRow;
@property (nonatomic, assign) BOOL disablePersistence;

@property (nonatomic, copy) NSArray *displayedRows;
@property (nonatomic, copy) NSArray<NSArray<NSString *> *> *formattedRows;
@property (nonatomic, copy) NSArray *displayedRowKeys;
@property (nonatomic, assign) pid_t selectedPID;
@property (nonatomic, copy) NSString *selectedInterface;
@property (nonatomic, assign) NSUInteger themeFlushCount;
@property (nonatomic, assign) NSUInteger tableDiffSkips;
@end

@implementation PLAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _harmonyNotifyToken = -1;
        atomic_init(&_themeRefreshPending, false);
        memset(&_idleState, 0, sizeof(_idleState));
        pl_overview_visual_key_init(&_lastSummaryKey);
        _collector = [[PLMetricsCollector alloc] init];
        _refreshInterval = 2.0;
        _activeTab = PLTabCPU;
        _processFilter = PLFilterAllProcesses;
        _selectedPID = -1;
        _initialSelectRow = -1;
        _inspectorsByPID = [[NSMutableDictionary alloc] init];
        for (int t = 0; t < 5; t++) {
            _visibleColsByTab[t] = [PLDefaultColumnsForTab((PLTabIndex)t) mutableCopy];
            _savedWidthsByTab[t] = [[NSMutableDictionary alloc] init];
            _sortKeyByTab[t] = PLDefaultSortKeyForTab((PLTabIndex)t);
            _sortAscByTab[t] = NO;
            _userResizedTab[t] = NO;
        }
        [self _loadPreferences];
    }
    return self;
}

- (void)dealloc {
    [self _stopRefreshTimer];
    if (_harmonyNotifyToken >= 0) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

#pragma mark - Preferences Persistence (Columns, Widths, Sort)

- (void)_loadPreferences {
    if (self.disablePersistence) return;
    NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
    for (int t = 0; t < 5; t++) {
        NSString *colsKey = [NSString stringWithFormat:@"PLTabCols_%d", t];
        NSArray *savedCols = [ud arrayForKey:colsKey];
        if (savedCols.count > 0 && t != PLTabNetwork) {
            NSMutableArray<NSString *> *valid = [NSMutableArray array];
            for (id item in savedCols) {
                if ([item isKindOfClass:[NSString class]] &&
                    PLFindColSpec((NSString *)item, (PLTabIndex)t) != NULL &&
                    ![valid containsObject:item]) {
                    [valid addObject:item];
                }
            }
            if (![valid containsObject:@"name"]) {
                [valid insertObject:@"name" atIndex:0];
            }
            if (valid.count > 0) {
                _visibleColsByTab[t] = valid;
            }
        }

        NSString *wKey = [NSString stringWithFormat:@"PLTabWidths_%d", t];
        NSDictionary *savedW = [ud dictionaryForKey:wKey];
        if ([savedW isKindOfClass:[NSDictionary class]] && savedW.count > 0) {
            [_savedWidthsByTab[t] addEntriesFromDictionary:savedW];
            _userResizedTab[t] = YES;
        }

        NSString *skKey = [NSString stringWithFormat:@"PLTabSortKey_%d", t];
        NSString *savedSK = [ud stringForKey:skKey];
        if (savedSK.length > 0 && PLFindColSpec(savedSK, (PLTabIndex)t) != NULL) {
            _sortKeyByTab[t] = savedSK;
            NSString *saKey = [NSString stringWithFormat:@"PLTabSortAsc_%d", t];
            _sortAscByTab[t] = [ud boolForKey:saKey];
        }
    }
}

- (void)_savePreferencesForTab:(PLTabIndex)tab {
    if (self.disablePersistence || tab < 0 || tab >= 5) return;
    NSUserDefaults *ud = [NSUserDefaults standardUserDefaults];
    if (tab != PLTabNetwork) {
        [ud setObject:_visibleColsByTab[tab] forKey:[NSString stringWithFormat:@"PLTabCols_%d", (int)tab]];
    }
    if (_savedWidthsByTab[tab].count > 0) {
        [ud setObject:_savedWidthsByTab[tab] forKey:[NSString stringWithFormat:@"PLTabWidths_%d", (int)tab]];
    }
    if (_sortKeyByTab[tab].length > 0) {
        [ud setObject:_sortKeyByTab[tab] forKey:[NSString stringWithFormat:@"PLTabSortKey_%d", (int)tab]];
        [ud setBool:_sortAscByTab[tab] forKey:[NSString stringWithFormat:@"PLTabSortAsc_%d", (int)tab]];
    }
}

#pragma mark - Window Title & Standard Menus

- (NSString *)_filterDisplayName {
    switch (self.processFilter) {
    case PLFilterMyProcesses:
        return @"My Processes";
    case PLFilterSystemProcesses:
        return @"System Processes";
    case PLFilterAllProcesses:
    default:
        return @"All Processes";
    }
}

- (void)_updateWindowTitle {
    if (!self.window) return;
    if (self.activeTab == PLTabNetwork) {
        [self.window setTitle:@"Pulse (Network)"];
    } else {
        [self.window setTitle:[NSString stringWithFormat:@"Pulse (%@)", [self _filterDisplayName]]];
    }
}

- (void)_setupMainMenu {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];

    /* Pulse (Application) menu */
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"Pulse" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Pulse"];
    [appMenu addItemWithTitle:@"About Pulse" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Hide Pulse" action:@selector(hide:) keyEquivalent:@"h"];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Quit Pulse" action:@selector(terminate:) keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [mainMenu addItem:appItem];

    /* File menu */
    NSMenuItem *fileItem = [[NSMenuItem alloc] initWithTitle:@"File" action:NULL keyEquivalent:@""];
    NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
    NSMenuItem *inspectItem = [fileMenu addItemWithTitle:@"Inspect Process"
                                                  action:@selector(onInspectProcess:)
                                           keyEquivalent:@"i"];
    [inspectItem setTarget:self];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [fileMenu addItemWithTitle:@"Close" action:@selector(performClose:) keyEquivalent:@"w"];
    [fileItem setSubmenu:fileMenu];
    [mainMenu addItem:fileItem];

    /* Edit menu */
    NSMenuItem *editItem = [[NSMenuItem alloc] initWithTitle:@"Edit" action:NULL keyEquivalent:@""];
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [editMenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [editMenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    [editMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *findItem = [editMenu addItemWithTitle:@"Find..."
                                               action:@selector(onFocusSearch:)
                                        keyEquivalent:@"f"];
    [findItem setTarget:self];
    [editItem setSubmenu:editMenu];
    [mainMenu addItem:editItem];

    /* View menu */
    NSMenuItem *viewItem = [[NSMenuItem alloc] initWithTitle:@"View" action:NULL keyEquivalent:@""];
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    NSMenuItem *vAll = [viewMenu addItemWithTitle:@"All Processes" action:@selector(selectFilterAll:) keyEquivalent:@""];
    [vAll setTarget:self];
    NSMenuItem *vMy = [viewMenu addItemWithTitle:@"My Processes" action:@selector(selectFilterMy:) keyEquivalent:@""];
    [vMy setTarget:self];
    NSMenuItem *vSys = [viewMenu addItemWithTitle:@"System Processes" action:@selector(selectFilterSystem:) keyEquivalent:@""];
    [vSys setTarget:self];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *vQuit = [viewMenu addItemWithTitle:@"Quit Process..." action:@selector(onQuitProcess:) keyEquivalent:@""];
    [vQuit setTarget:self];
    NSMenuItem *vRefresh = [viewMenu addItemWithTitle:@"Update Now" action:@selector(onRefreshNow:) keyEquivalent:@"r"];
    [vRefresh setTarget:self];
    [viewItem setSubmenu:viewMenu];
    [mainMenu addItem:viewItem];

    /* Window menu */
    NSMenuItem *winItem = [[NSMenuItem alloc] initWithTitle:@"Window" action:NULL keyEquivalent:@""];
    NSMenu *winMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    [winMenu addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
    [winMenu addItemWithTitle:@"Zoom" action:@selector(performZoom:) keyEquivalent:@""];
    [winMenu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *cpuHistItem = [winMenu addItemWithTitle:@"CPU History"
                                                 action:@selector(onShowCPUHistory:)
                                          keyEquivalent:@"3"];
    [cpuHistItem setTarget:self];
    [winItem setSubmenu:winMenu];
    [mainMenu addItem:winItem];
    if ([NSApp respondsToSelector:@selector(setWindowsMenu:)]) {
        [NSApp setWindowsMenu:winMenu];
    }

    /* Help menu */
    NSMenuItem *helpItem = [[NSMenuItem alloc] initWithTitle:@"Help" action:NULL keyEquivalent:@""];
    NSMenu *helpMenu = [[NSMenu alloc] initWithTitle:@"Help"];
    NSMenuItem *hItem = [helpMenu addItemWithTitle:@"Pulse Help"
                                            action:@selector(onShowHelp:)
                                     keyEquivalent:@"?"];
    [hItem setTarget:self];
    [helpItem setSubmenu:helpMenu];
    [mainMenu addItem:helpItem];

    [NSApp setMainMenu:mainMenu];
}

- (void)onFocusSearch:(id)sender {
    (void)sender;
    if (self.window && self.searchField) {
        [self.window makeFirstResponder:self.searchField];
    }
}

- (void)onShowHelp:(id)sender {
    (void)sender;
    NSAlert *a = [[NSAlert alloc] init];
    a.messageText = @"Pulse — EdenOS Activity Monitor";
    a.informativeText = @"Click column headers to sort, drag dividers to resize, right-click the header to show or hide columns, double-click a process or press Cmd-I to inspect it, and click CPU LOAD for per-core history.";
    [a runModal];
}

#pragma mark - Window & Views Construction

- (void)_buildWindow {
    BOOL dark = self.forcedAppearance ? self.forcedDark : [PLTheme detectSystemDarkMode];
    self.theme = [PLTheme themeForDark:dark inactive:self.forcedInactive];

    CGFloat winW = self.launchMinSize ? kPLMinW : kPLDefaultW;
    CGFloat winH = self.launchMinSize ? kPLMinH : kPLDefaultH;
    NSRect frame = NSMakeRect(120.0, 120.0, winW, winH);
    NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                      NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable |
                      NSWindowStyleMaskFullSizeContentView;
    self.window = [[NSWindow alloc] initWithContentRect:frame
                                              styleMask:mask
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    if ([self.window respondsToSelector:@selector(setTitlebarAppearsTransparent:)]) {
        [self.window setTitlebarAppearsTransparent:YES];
    }
    if ([self.window respondsToSelector:@selector(setTitlebarSeparatorStyle:)]) {
        [self.window setTitlebarSeparatorStyle:NSTitlebarSeparatorStyleNone];
    }
    [self.window setMinSize:NSMakeSize(kPLMinW, kPLMinH)];
    [self.window setDelegate:self];

    NSView *content = [self.window contentView];
    [content setAutoresizesSubviews:NO];

    /* Top Catalina toolbar bar */
    self.toolbarView = [[PLToolbarView alloc] initWithFrame:NSZeroRect];
    self.toolbarView.theme = self.theme;
    [content addSubview:self.toolbarView];

    self.quitButton = [[PLToolbarButton alloc] initWithFrame:NSZeroRect];
    self.quitButton.glyph = PLToolbarGlyphQuit;
    self.quitButton.theme = self.theme;
    self.quitButton.target = self;
    self.quitButton.action = @selector(onQuitProcess:);
    self.quitButton.toolTip = @"Quit Process";
    [self.quitButton setEnabled:NO];
    [self.toolbarView addSubview:self.quitButton];

    self.infoButton = [[PLToolbarButton alloc] initWithFrame:NSZeroRect];
    self.infoButton.glyph = PLToolbarGlyphInfo;
    self.infoButton.theme = self.theme;
    self.infoButton.target = self;
    self.infoButton.action = @selector(onInspectProcess:);
    self.infoButton.toolTip = @"Inspect Process";
    [self.infoButton setEnabled:NO];
    [self.toolbarView addSubview:self.infoButton];

    self.actionsButton = [[PLToolbarButton alloc] initWithFrame:NSZeroRect];
    self.actionsButton.glyph = PLToolbarGlyphActions;
    self.actionsButton.theme = self.theme;
    self.actionsButton.target = self;
    self.actionsButton.action = @selector(onActionsMenu:);
    self.actionsButton.toolTip = @"Actions & Filter";
    [self.toolbarView addSubview:self.actionsButton];

    self.tabBar = [[PLTabBarControl alloc] initWithFrame:NSZeroRect];
    self.tabBar.titles = @[ @"CPU", @"Memory", @"Energy", @"Disk", @"Network" ];
    self.tabBar.selectedSegment = self.activeTab;
    self.tabBar.theme = self.theme;
    self.tabBar.target = self;
    self.tabBar.action = @selector(onTabChanged:);
    [self.toolbarView addSubview:self.tabBar];

    self.searchField = [[PLSearchField alloc] initWithFrame:NSZeroRect];
    if ([[self.searchField cell] respondsToSelector:@selector(setPlaceholderString:)]) {
        [[self.searchField cell] setPlaceholderString:@"Search"];
    }
    [self.searchField setFont:PLSystemFont(12.0, NSFontWeightRegular)];
    self.searchField.theme = self.theme;
    [self.searchField setDelegate:self];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(onSearchChanged:)];
    [self.toolbarView addSubview:self.searchField];

    /* Standard NSTableView inside NSScrollView with horizontal scrolling enabled */
    self.scrollView = [[NSScrollView alloc] initWithFrame:NSZeroRect];
    [self.scrollView setHasVerticalScroller:YES];
    [self.scrollView setHasHorizontalScroller:YES];
    [self.scrollView setAutohidesScrollers:YES];
    [self.scrollView setBorderType:NSNoBorder];
    [self.scrollView setDrawsBackground:YES];

    self.tableView = [[PLTableView alloc] initWithFrame:NSZeroRect];
    self.tableView.theme = self.theme;
    if ([self.tableView respondsToSelector:@selector(setStyle:)]) {
        [self.tableView setStyle:NSTableViewStylePlain];
    }
    [self.tableView setRowHeight:kPLRowH];
    [self.tableView setIntercellSpacing:NSMakeSize(0.0, 0.0)];
    [self.tableView setUsesAlternatingRowBackgroundColors:YES];
    [self.tableView setAllowsColumnResizing:YES];
    [self.tableView setAllowsColumnReordering:NO];
    [self.tableView setAllowsMultipleSelection:NO];
    [self.tableView setAllowsEmptySelection:YES];
    if ([self.tableView respondsToSelector:@selector(setColumnAutoresizingStyle:)]) {
        [self.tableView setColumnAutoresizingStyle:NSTableViewNoColumnAutoresizing];
    }
    [self.tableView setDataSource:self];
    [self.tableView setDelegate:self];
    [self.tableView setTarget:self];
    [self.tableView setDoubleAction:@selector(onInspectProcess:)];

    __weak PLAppController *weakSelf = self;
    PLTableHeaderView *hdr = [[PLTableHeaderView alloc] initWithFrame:NSMakeRect(0, 0, winW, kPLHeaderH)];
    hdr.contextMenuProvider = ^NSMenu *(NSEvent *event) {
        (void)event;
        return [weakSelf _buildHeaderContextMenu];
    };
    [self.tableView setHeaderView:hdr];
    [self.scrollView setDocumentView:self.tableView];
    [content addSubview:self.scrollView];

    /* Catalina 115pt bottom summary panel */
    self.summaryView = [[PLSummaryPanelView alloc] initWithFrame:NSZeroRect];
    self.summaryView.theme = self.theme;
    self.summaryView.activeTab = self.activeTab;
    self.summaryView.onCPUHistoryClicked = ^{
        [weakSelf onShowCPUHistory:nil];
    };
    [content addSubview:self.summaryView];

    [self _updateWindowTitle];
    [self _rebuildColumnsForActiveTab];
    [self _applyThemeNow];
    [self _layoutSubviews];
}

#pragma mark - Header Right-Click Column Menu

- (NSMenu *)_buildHeaderContextMenu {
    if (self.activeTab == PLTabNetwork) {
        return nil;
    }
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Columns"];
    NSArray<NSString *> *visible = _visibleColsByTab[self.activeTab];
    for (NSUInteger i = 1; i < kAllProcessColCount; i++) { /* skip "name" — Process Name always stays */
        NSString *ident = [NSString stringWithUTF8String:kAllProcessCols[i].ident];
        NSString *title = [NSString stringWithUTF8String:kAllProcessCols[i].title];
        NSMenuItem *item = [menu addItemWithTitle:title
                                           action:@selector(onToggleColumnMenuItem:)
                                    keyEquivalent:@""];
        item.target = self;
        item.representedObject = ident;
        item.state = [visible containsObject:ident] ? NSControlStateValueOn : NSControlStateValueOff;
    }
    return menu;
}

- (void)onToggleColumnMenuItem:(NSMenuItem *)sender {
    NSString *ident = sender.representedObject;
    if (!ident || [ident isEqualToString:@"name"] || self.activeTab == PLTabNetwork) {
        return;
    }
    NSMutableArray<NSString *> *visible = _visibleColsByTab[self.activeTab];
    if ([visible containsObject:ident]) {
        if (visible.count > 2) {
            [visible removeObject:ident];
        }
    } else {
        [visible addObject:ident];
    }
    [self _savePreferencesForTab:self.activeTab];
    [self _rebuildColumnsForActiveTab];
    [self _updateTableDiffOnly];
}

#pragma mark - Table Columns & Width Preservation

- (void)_rebuildColumnsForActiveTab {
    _suppressColumnResizeSave = YES;

    NSArray<NSTableColumn *> *existing = [[self.tableView tableColumns] copy];
    for (NSTableColumn *col in existing) {
        [self.tableView removeTableColumn:col];
    }

    NSArray<NSString *> *colIdents = _visibleColsByTab[self.activeTab];
    NSString *activeSortKey = _sortKeyByTab[self.activeTab];
    BOOL activeSortAsc = _sortAscByTab[self.activeTab];
    NSDictionary<NSString *, NSNumber *> *savedW = _savedWidthsByTab[self.activeTab];

    for (NSUInteger i = 0; i < colIdents.count; i++) {
        NSString *ident = colIdents[i];
        const PLColSpec *spec = PLFindColSpec(ident, self.activeTab);
        if (!spec) continue;

        NSString *title = [NSString stringWithUTF8String:spec->title];
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:ident];
        NSNumber *customW = savedW[ident];
        CGFloat w = (customW != nil && customW.doubleValue >= spec->minWidth)
            ? (CGFloat)customW.doubleValue
            : spec->width;
        [col setMinWidth:spec->minWidth];
        [col setMaxWidth:1000.0];
        [col setWidth:w];
        [col setResizingMask:NSTableColumnUserResizingMask | NSTableColumnAutoresizingMask];
        [col setEditable:NO];

        PLTableHeaderCell *hc = [[PLTableHeaderCell alloc] initTextCell:title];
        hc.rightAligned = spec->rightAlign;
        hc.isLastColumn = (i + 1 == colIdents.count);
        hc.theme = self.theme;
        hc.sortActive = [ident isEqualToString:activeSortKey];
        hc.sortAscending = activeSortAsc;
        [col setHeaderCell:hc];

        NSSortDescriptor *proto = [NSSortDescriptor sortDescriptorWithKey:ident
                                                                ascending:!spec->defaultDesc];
        [col setSortDescriptorPrototype:proto];

        if (i == 0) {
            PLProcessNameCell *nc = [[PLProcessNameCell alloc] initTextCell:@""];
            [nc setFont:PLSystemFont(12.0, NSFontWeightRegular)];
            [nc setLineBreakMode:NSLineBreakByTruncatingTail];
            [nc setDrawsBackground:NO];
            [col setDataCell:nc];
        } else {
            PLNumericCell *tc = [[PLNumericCell alloc] initTextCell:@""];
            tc.rightAligned = spec->rightAlign;
            tc.isLastColumn = (i + 1 == colIdents.count);
            [tc setFont:spec->rightAlign ? PLTabularFont(12.0, NSFontWeightRegular)
                                         : PLSystemFont(12.0, NSFontWeightRegular)];
            [tc setLineBreakMode:NSLineBreakByTruncatingTail];
            [tc setDrawsBackground:NO];
            [col setDataCell:tc];
        }

        [self.tableView addTableColumn:col];
    }

    if (activeSortKey.length > 0) {
        NSSortDescriptor *sd = [NSSortDescriptor sortDescriptorWithKey:activeSortKey
                                                             ascending:activeSortAsc];
        [self.tableView setSortDescriptors:@[ sd ]];
    }

    self.displayedRowKeys = @[];
    self.formattedRows = @[];
    [self _fitColumnsToTableWidth];
    _suppressColumnResizeSave = NO;
}

- (void)_fitColumnsToTableWidth {
    NSArray<NSTableColumn *> *cols = [self.tableView tableColumns];
    if (cols.count < 2) return;
    /* Never undo user-dragged column widths; horizontal scrolling handles overflow */
    if (_userResizedTab[self.activeTab]) {
        [self.tableView tile];
        return;
    }
    CGFloat availW = [self.scrollView contentSize].width;
    if (availW < 320.0) availW = [self.scrollView frame].size.width;
    if (availW < 320.0) availW = kPLDefaultW;

    CGFloat spacing = [self.tableView intercellSpacing].width * (CGFloat)cols.count + 16.0;
    CGFloat otherSum = 0.0;
    for (NSUInteger i = 1; i < cols.count; i++) {
        otherSum += cols[i].width;
    }
    NSTableColumn *firstCol = cols[0];
    CGFloat targetFirst = floor(availW - otherSum - spacing);
    if (targetFirst < firstCol.minWidth) {
        targetFirst = firstCol.minWidth;
    }
    _suppressColumnResizeSave = YES;
    [firstCol setWidth:targetFirst];
    [self.tableView tile];
    _suppressColumnResizeSave = NO;
}

- (void)tableViewColumnDidResize:(NSNotification *)notification {
    if (_suppressColumnResizeSave) return;
    NSTableColumn *col = notification.userInfo[@"NSTableColumn"];
    if (!col) {
        /* Fallback: save all current column widths */
        for (NSTableColumn *c in [self.tableView tableColumns]) {
            if (c.identifier) {
                _savedWidthsByTab[self.activeTab][c.identifier] = @(c.width);
            }
        }
    } else if (col.identifier) {
        _savedWidthsByTab[self.activeTab][col.identifier] = @(col.width);
    }
    _userResizedTab[self.activeTab] = YES;
    [self _savePreferencesForTab:self.activeTab];
}

- (void)_updateHeaderSortIndicators {
    NSString *activeKey = _sortKeyByTab[self.activeTab];
    BOOL asc = _sortAscByTab[self.activeTab];
    for (NSTableColumn *col in [self.tableView tableColumns]) {
        id hc = [col headerCell];
        if ([hc isKindOfClass:[PLTableHeaderCell class]]) {
            PLTableHeaderCell *phc = (PLTableHeaderCell *)hc;
            phc.theme = self.theme;
            phc.sortActive = [col.identifier isEqualToString:activeKey];
            phc.sortAscending = asc;
        }
    }
    [[self.tableView headerView] setNeedsDisplay:YES];
}

- (void)_layoutSubviews {
    if (!self.window) return;
    NSView *content = [self.window contentView];
    if (!content) return;
    NSRect cb = [content bounds];
    CGFloat bw = MAX(kPLMinW, cb.size.width);
    CGFloat bh = MAX(240.0, cb.size.height);

    [self.toolbarView setFrame:NSMakeRect(0.0, bh - kPLToolbarH, bw, kPLToolbarH)];
    CGFloat btnY = 5.0;
    [self.quitButton setFrame:NSMakeRect(8.0, btnY, 28.0, 22.0)];
    [self.infoButton setFrame:NSMakeRect(42.0, btnY, 28.0, 22.0)];
    [self.actionsButton setFrame:NSMakeRect(76.0, btnY, 36.0, 22.0)];

    CGFloat searchW = MIN(170.0, MAX(120.0, bw - 540.0));
    CGFloat searchX = bw - 8.0 - searchW;
    [self.searchField setFrame:NSMakeRect(searchX, btnY, searchW, 22.0)];

    CGFloat tabW = MIN(340.0, MAX(250.0, searchX - 132.0));
    CGFloat tabX = floor((bw - tabW) * 0.5);
    if (tabX < 120.0) tabX = 120.0;
    if (tabX + tabW > searchX - 8.0) tabX = MAX(120.0, searchX - 8.0 - tabW);
    [self.tabBar setFrame:NSMakeRect(tabX, btnY, tabW, 22.0)];

    [self.summaryView setFrame:NSMakeRect(0.0, 0.0, bw, kPLBottomH)];

    CGFloat tableH = MAX(80.0, bh - kPLToolbarH - kPLBottomH);
    [self.scrollView setFrame:NSMakeRect(0.0, kPLBottomH, bw, tableH)];
    [self.scrollView tile];
    [self _fitColumnsToTableWidth];
}

#pragma mark - Theme Management (Main-Thread Deduplicated)

- (void)_applyThemeNow {
    PLTheme *t = self.theme;
    if (t.appearance) {
        [NSAppearance setCurrentAppearance:t.appearance];
        if (NSApp) [NSApp setAppearance:t.appearance];
        [self.window setAppearance:t.appearance];
        [self.toolbarView setAppearance:t.appearance];
        [self.scrollView setAppearance:t.appearance];
        [self.tableView setAppearance:t.appearance];
        [self.summaryView setAppearance:t.appearance];
    }
    [self.window setBackgroundColor:t.bottomBg];
    self.toolbarView.theme = t;
    self.quitButton.theme = t;
    self.infoButton.theme = t;
    self.actionsButton.theme = t;
    self.tabBar.theme = t;
    self.searchField.theme = t;
    self.tableView.theme = t;
    self.summaryView.theme = t;
    [self.scrollView setBackgroundColor:t.rowEvenBg];
    [self.tableView setBackgroundColor:t.rowEvenBg];
    [self _updateHeaderSortIndicators];

    [self.toolbarView setNeedsDisplay:YES];
    [self.quitButton setNeedsDisplay:YES];
    [self.infoButton setNeedsDisplay:YES];
    [self.actionsButton setNeedsDisplay:YES];
    [self.tabBar setNeedsDisplay:YES];
    [self.searchField setNeedsDisplay:YES];
    [self.tableView setNeedsDisplay:YES];
    [self.summaryView setNeedsDisplay:YES];

    for (PLInspectorWindowController *ic in self.inspectorsByPID.allValues) {
        [ic applyTheme:t];
    }
    if (self.cpuHistoryController) {
        [self.cpuHistoryController applyTheme:t];
    }
    self.themeFlushCount++;
}

- (void)_refreshThemeIfNeeded {
    if (![NSThread isMainThread]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            [self _refreshThemeIfNeeded];
        });
        return;
    }
    BOOL dark = self.forcedAppearance ? self.forcedDark : [PLTheme detectSystemDarkMode];
    BOOL inactive = self.forcedInactive || (self.window != nil && ![self.window isKeyWindow]);
    if (self.theme.dark != dark || self.theme.inactive != inactive) {
        self.theme = [PLTheme themeForDark:dark inactive:inactive];
        [self _applyThemeNow];
    }
}

#pragma mark - Filtering, Sorting & Diff-Only Table Update

- (NSString *)_formatProcess:(PLProcessInfo *)p forColumn:(NSString *)ident {
    if ([ident isEqualToString:@"name"]) return p.name ?: @"";
    if ([ident isEqualToString:@"pid"]) return [NSString stringWithFormat:@"%d", (int)p.pid];
    if ([ident isEqualToString:@"user"]) return p.username ?: @"-";
    if ([ident isEqualToString:@"kind"]) return p.kind ?: @"-";
    if ([ident isEqualToString:@"cpu"]) {
        return (p.hasTaskInfo || p.hasRusage) ? [NSString stringWithFormat:@"%.1f", p.cpuPercent] : @"-";
    }
    if ([ident isEqualToString:@"cputime"]) {
        return (p.hasTaskInfo || p.hasRusage) ? [PLMetricsCollector formatCPUTime:p.cpuTimeSeconds] : @"-";
    }
    if ([ident isEqualToString:@"threads"]) {
        return p.hasTaskInfo ? PLFormatGroupedUInt64((uint64_t)p.threadCount) : @"-";
    }
    if ([ident isEqualToString:@"ports"]) {
        return p.hasPorts ? PLFormatGroupedUInt64((uint64_t)p.portCount) : @"-";
    }
    if ([ident isEqualToString:@"idlewkups"]) {
        return p.hasRusage ? PLFormatGroupedUInt64(p.idleWakeups) : @"-";
    }
    if ([ident isEqualToString:@"intwkups"]) {
        return p.hasRusage ? PLFormatGroupedUInt64(p.interruptWakeups) : @"-";
    }
    if ([ident isEqualToString:@"mem"]) {
        if (p.hasRusage && p.physFootprintBytes > 0) return [PLMetricsCollector formatBytes:p.physFootprintBytes];
        if (p.hasTaskInfo) return [PLMetricsCollector formatBytes:p.rssBytes];
        return @"-";
    }
    if ([ident isEqualToString:@"realmem"]) {
        return (p.hasTaskInfo || p.hasRusage) ? [PLMetricsCollector formatBytes:p.rssBytes] : @"-";
    }
    if ([ident isEqualToString:@"privmem"]) {
        return p.hasMemoryDetail ? [PLMetricsCollector formatBytes:p.privateBytes] : @"-";
    }
    if ([ident isEqualToString:@"sharedmem"]) {
        return p.hasMemoryDetail ? [PLMetricsCollector formatBytes:p.sharedBytes] : @"-";
    }
    if ([ident isEqualToString:@"compmem"]) {
        return p.hasMemoryDetail ? [PLMetricsCollector formatBytes:p.compressedBytes] : @"-";
    }
    if ([ident isEqualToString:@"purgemem"]) {
        return p.hasMemoryDetail ? [PLMetricsCollector formatBytes:p.purgeableBytes] : @"-";
    }
    if ([ident isEqualToString:@"diskread"]) {
        return p.hasDiskIO ? [PLMetricsCollector formatBytes:p.diskReadBytes] : @"-";
    }
    if ([ident isEqualToString:@"diskwrite"]) {
        return p.hasDiskIO ? [PLMetricsCollector formatBytes:p.diskWriteBytes] : @"-";
    }
    return @"-";
}

- (NSArray<NSString *> *)_formatRowObject:(id)obj forTab:(PLTabIndex)tab {
    if (tab == PLTabNetwork) {
        PLNetworkInterfaceInfo *ni = (PLNetworkInterfaceInfo *)obj;
        return @[
            ni.name ?: @"",
            PLFormatGroupedUInt64(ni.packetsIn),
            PLFormatGroupedUInt64(ni.packetsOut),
            [PLMetricsCollector formatBytes:ni.bytesIn],
            [PLMetricsCollector formatBytes:ni.bytesOut],
        ];
    }
    PLProcessInfo *p = (PLProcessInfo *)obj;
    NSArray<NSString *> *cols = _visibleColsByTab[tab];
    NSMutableArray<NSString *> *vals = [NSMutableArray arrayWithCapacity:cols.count];
    for (NSString *ident in cols) {
        [vals addObject:[self _formatProcess:p forColumn:ident]];
    }
    return vals;
}

static uint64_t PLProcessMemMetric(PLProcessInfo *p) {
    if (p.hasRusage && p.physFootprintBytes > 0) return p.physFootprintBytes;
    return p.rssBytes;
}

- (NSArray *)_buildSortedRows {
    NSString *q = [[(self.searchField ? [self.searchField stringValue] : @"")
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]
        lowercaseString];
    NSString *sortKey = _sortKeyByTab[self.activeTab];
    BOOL asc = _sortAscByTab[self.activeTab];

    if (self.activeTab == PLTabNetwork) {
        NSArray<PLNetworkInterfaceInfo *> *allIf = self.latestSnapshot.interfaces ?: @[];
        NSMutableArray<PLNetworkInterfaceInfo *> *filtered =
            [NSMutableArray arrayWithCapacity:allIf.count];
        for (PLNetworkInterfaceInfo *ni in allIf) {
            if (q.length == 0 || [[ni.name lowercaseString] containsString:q]) {
                [filtered addObject:ni];
            }
        }
        [filtered sortUsingComparator:^NSComparisonResult(PLNetworkInterfaceInfo *a,
                                                          PLNetworkInterfaceInfo *b) {
            NSComparisonResult r = NSOrderedSame;
            if ([sortKey isEqualToString:@"ifname"]) {
                r = [a.name localizedCaseInsensitiveCompare:b.name];
            } else if ([sortKey isEqualToString:@"pktin"]) {
                r = (a.packetsIn < b.packetsIn) ? NSOrderedAscending : ((a.packetsIn > b.packetsIn) ? NSOrderedDescending : NSOrderedSame);
            } else if ([sortKey isEqualToString:@"pktout"]) {
                r = (a.packetsOut < b.packetsOut) ? NSOrderedAscending : ((a.packetsOut > b.packetsOut) ? NSOrderedDescending : NSOrderedSame);
            } else if ([sortKey isEqualToString:@"bytesout"]) {
                r = (a.bytesOut < b.bytesOut) ? NSOrderedAscending : ((a.bytesOut > b.bytesOut) ? NSOrderedDescending : NSOrderedSame);
            } else {
                r = (a.bytesIn < b.bytesIn) ? NSOrderedAscending : ((a.bytesIn > b.bytesIn) ? NSOrderedDescending : NSOrderedSame);
            }
            if (r == NSOrderedSame) r = [a.name localizedCaseInsensitiveCompare:b.name];
            return asc ? r : (NSComparisonResult)(-r);
        }];
        return filtered;
    }

    NSArray<PLProcessInfo *> *all = self.latestSnapshot.processes ?: @[];
    uid_t myUID = getuid();
    NSMutableArray<PLProcessInfo *> *filtered = [NSMutableArray arrayWithCapacity:all.count];
    for (PLProcessInfo *p in all) {
        if (self.processFilter == PLFilterMyProcesses && p.uid != myUID) continue;
        if (self.processFilter == PLFilterSystemProcesses && p.uid != 0) continue;
        if (q.length > 0) {
            NSString *pidStr = [NSString stringWithFormat:@"%d", (int)p.pid];
            if (![[p.name lowercaseString] containsString:q] &&
                ![[p.username lowercaseString] containsString:q] && ![pidStr containsString:q]) {
                continue;
            }
        }
        [filtered addObject:p];
    }

    [filtered sortUsingComparator:^NSComparisonResult(PLProcessInfo *a, PLProcessInfo *b) {
        NSComparisonResult r = NSOrderedSame;
        if ([sortKey isEqualToString:@"name"]) {
            r = [a.name localizedCaseInsensitiveCompare:b.name];
        } else if ([sortKey isEqualToString:@"user"]) {
            r = [a.username localizedCaseInsensitiveCompare:b.username];
        } else if ([sortKey isEqualToString:@"kind"]) {
            r = [a.kind localizedCaseInsensitiveCompare:b.kind];
        } else if ([sortKey isEqualToString:@"pid"]) {
            r = (a.pid < b.pid) ? NSOrderedAscending : ((a.pid > b.pid) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"threads"]) {
            r = (a.threadCount < b.threadCount) ? NSOrderedAscending : ((a.threadCount > b.threadCount) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"ports"]) {
            r = (a.portCount < b.portCount) ? NSOrderedAscending : ((a.portCount > b.portCount) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"cputime"]) {
            r = (a.cpuTimeSeconds < b.cpuTimeSeconds) ? NSOrderedAscending : ((a.cpuTimeSeconds > b.cpuTimeSeconds) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"idlewkups"]) {
            r = (a.idleWakeups < b.idleWakeups) ? NSOrderedAscending : ((a.idleWakeups > b.idleWakeups) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"intwkups"]) {
            r = (a.interruptWakeups < b.interruptWakeups) ? NSOrderedAscending : ((a.interruptWakeups > b.interruptWakeups) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"mem"]) {
            uint64_t ma = PLProcessMemMetric(a), mb = PLProcessMemMetric(b);
            r = (ma < mb) ? NSOrderedAscending : ((ma > mb) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"realmem"]) {
            r = (a.rssBytes < b.rssBytes) ? NSOrderedAscending : ((a.rssBytes > b.rssBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"privmem"]) {
            r = (a.privateBytes < b.privateBytes) ? NSOrderedAscending : ((a.privateBytes > b.privateBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"sharedmem"]) {
            r = (a.sharedBytes < b.sharedBytes) ? NSOrderedAscending : ((a.sharedBytes > b.sharedBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"compmem"]) {
            r = (a.compressedBytes < b.compressedBytes) ? NSOrderedAscending : ((a.compressedBytes > b.compressedBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"purgemem"]) {
            r = (a.purgeableBytes < b.purgeableBytes) ? NSOrderedAscending : ((a.purgeableBytes > b.purgeableBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"diskread"]) {
            r = (a.diskReadBytes < b.diskReadBytes) ? NSOrderedAscending : ((a.diskReadBytes > b.diskReadBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"diskwrite"]) {
            r = (a.diskWriteBytes < b.diskWriteBytes) ? NSOrderedAscending : ((a.diskWriteBytes > b.diskWriteBytes) ? NSOrderedDescending : NSOrderedSame);
        } else {
            r = (a.cpuPercent < b.cpuPercent) ? NSOrderedAscending : ((a.cpuPercent > b.cpuPercent) ? NSOrderedDescending : NSOrderedSame);
        }
        if (r == NSOrderedSame) {
            return (a.pid < b.pid) ? NSOrderedAscending : ((a.pid > b.pid) ? NSOrderedDescending : NSOrderedSame);
        }
        return asc ? r : (NSComparisonResult)(-r);
    }];
    return filtered;
}

- (void)_updateTableDiffOnly {
    NSArray *newRows = [self _buildSortedRows];
    NSUInteger n = newRows.count;
    NSMutableArray *newKeys = [NSMutableArray arrayWithCapacity:n];
    NSMutableArray<NSArray<NSString *> *> *newFormatted = [NSMutableArray arrayWithCapacity:n];

    BOOL isNet = (self.activeTab == PLTabNetwork);
    for (NSUInteger i = 0; i < n; i++) {
        id obj = newRows[i];
        [newKeys addObject:isNet ? (((PLNetworkInterfaceInfo *)obj).name ?: @"")
                                 : @(((PLProcessInfo *)obj).pid)];
        [newFormatted addObject:[self _formatRowObject:obj forTab:self.activeTab]];
    }

    BOOL sameOrder = (n == self.displayedRowKeys.count);
    if (sameOrder) {
        for (NSUInteger i = 0; i < n; i++) {
            if (![newKeys[i] isEqual:self.displayedRowKeys[i]]) {
                sameOrder = NO;
                break;
            }
        }
    }

    NSArray<NSArray<NSString *> *> *oldFormatted = self.formattedRows;
    self.displayedRows = newRows;
    self.displayedRowKeys = newKeys;
    self.formattedRows = newFormatted;

    if (sameOrder && n > 0) {
        NSMutableIndexSet *dirtyRows = [NSMutableIndexSet indexSet];
        for (NSUInteger i = 0; i < n; i++) {
            if (![newFormatted[i] isEqualToArray:oldFormatted[i]]) {
                [dirtyRows addIndex:i];
            }
        }
        if (dirtyRows.count == 0) {
            self.tableDiffSkips++;
        } else {
            NSIndexSet *allCols =
                [NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, self.tableView.numberOfColumns)];
            [self.tableView reloadDataForRowIndexes:dirtyRows columnIndexes:allCols];
        }
    } else {
        [self.tableView reloadData];
        [self _restoreSelection];
    }

    [self _updateToolbarButtonStates];
    [self _refreshOpenInspectors];
}

- (void)_restoreSelection {
    NSInteger matchRow = -1;
    if (self.activeTab == PLTabNetwork) {
        if (self.selectedInterface.length > 0) {
            for (NSUInteger i = 0; i < self.displayedRows.count; i++) {
                PLNetworkInterfaceInfo *ni = self.displayedRows[i];
                if ([ni.name isEqualToString:self.selectedInterface]) {
                    matchRow = (NSInteger)i;
                    break;
                }
            }
        }
    } else if (self.selectedPID >= 0) {
        for (NSUInteger i = 0; i < self.displayedRows.count; i++) {
            PLProcessInfo *p = self.displayedRows[i];
            if (p.pid == self.selectedPID) {
                matchRow = (NSInteger)i;
                break;
            }
        }
    }
    if (matchRow >= 0) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)matchRow]
                    byExtendingSelection:NO];
    } else {
        [self.tableView deselectAll:nil];
    }
}

- (PLProcessInfo *)_selectedProcess {
    if (self.activeTab == PLTabNetwork) return nil;
    NSInteger r = [self.tableView selectedRow];
    if (r >= 0 && (NSUInteger)r < self.displayedRows.count) {
        return (PLProcessInfo *)self.displayedRows[(NSUInteger)r];
    }
    return nil;
}

- (void)_updateToolbarButtonStates {
    PLProcessInfo *sel = [self _selectedProcess];
    BOOL canInspect = (sel != nil);
    BOOL canQuit = (sel != nil && sel.pid > 1 && sel.pid != getpid());
    [self.infoButton setEnabled:canInspect];
    [self.quitButton setEnabled:canQuit];
    [self.infoButton setNeedsDisplay:YES];
    [self.quitButton setNeedsDisplay:YES];
}

#pragma mark - Sampling & Timer Lifecycle

- (BOOL)_windowIsOccluded {
    if (!self.window) return NO;
    if ([self.window respondsToSelector:@selector(occlusionState)]) {
        return (([self.window occlusionState] & NSWindowOcclusionStateVisible) == 0);
    }
    return NO;
}

- (BOOL)_appIsForegroundActive {
    if (self.forcedInactive) return NO;
    if (NSApp && [NSApp respondsToSelector:@selector(isActive)]) {
        return [NSApp isActive];
    }
    return self.window ? [self.window isKeyWindow] : YES;
}

- (void)_startRefreshTimer {
    if (self.refreshTimer) return;
    NSTimeInterval eff = pl_idle_effective_interval(self.refreshInterval, [self _appIsForegroundActive]);
    self.refreshTimer = [NSTimer scheduledTimerWithTimeInterval:eff
                                                         target:self
                                                       selector:@selector(_onTimerTick:)
                                                       userInfo:nil
                                                        repeats:YES];
}

- (void)_rescheduleRefreshTimerIfRunning {
    if (!self.refreshTimer) return;
    [self _stopRefreshTimer];
    [self _startRefreshTimer];
}

- (void)_stopRefreshTimer {
    if (self.refreshTimer) {
        [self.refreshTimer invalidate];
        self.refreshTimer = nil;
    }
}

- (void)_onTimerTick:(NSTimer *)timer {
    (void)timer;
    BOOL hasWin = (self.window != nil);
    BOOL visible = hasWin && [self.window isVisible] && (!NSApp || ![NSApp isHidden]);
    BOOL mini = hasWin && [self.window isMiniaturized];
    BOOL occluded = [self _windowIsOccluded];
    if (!pl_idle_window_is_visible_and_unoccluded(hasWin, visible, mini, occluded)) {
        [self _stopRefreshTimer];
        _idleState.deferred_refresh = true;
        _idleState.skipped_redraws++;
        return;
    }
    [self _sampleAndUpdateUIForce:NO];
}

- (void)_sampleAndUpdateUIForce:(BOOL)forceRefresh {
    @autoreleasepool {
        BOOL hasWin = (self.window != nil);
        BOOL visible = hasWin && [self.window isVisible] && (!NSApp || ![NSApp isHidden]) &&
                       ![self _windowIsOccluded];
        BOOL mini = hasWin && [self.window isMiniaturized];
        if (!pl_idle_should_redraw_on_sample(&_idleState, hasWin, visible, mini, forceRefresh)) {
            [self _stopRefreshTimer];
            return;
        }
        if (pl_idle_should_poll_theme_on_sample(forceRefresh) ||
            atomic_exchange(&_themeRefreshPending, false)) {
            [self _refreshThemeIfNeeded];
        }

        BOOL hasInspectors = (self.inspectorsByPID.count > 0);
        PLMetricScope scope = PLMetricScopeAll;
        if (!forceRefresh && !hasInspectors) {
            if (!pl_idle_scope_needs_processes((int)self.activeTab, hasInspectors, forceRefresh)) {
                scope = PLMetricScopeNetwork;
            } else if (pl_idle_scope_needs_disk_io((int)self.activeTab, hasInspectors, forceRefresh)) {
                scope = PLMetricScopeDisk;
            } else {
                scope = (PLMetricScope)self.activeTab;
            }
        }
        PLSystemSnapshot *snap = [self.collector collectSnapshotForScope:scope];
        if (!snap) return;

        self.latestSnapshot = snap;
        [self.summaryView pushSampleFromSnapshot:snap];
        self.summaryView.snapshot = snap;
        pl_overview_visual_key_t curKey;
        pl_overview_visual_key_init(&curKey);
        curKey.valid = true;
        curKey.cpu_total_tenths = (int32_t)llround(snap.cpuTotalPercent * 10.0);
        curKey.cpu_user_tenths = (int32_t)llround(snap.cpuUserPercent * 10.0);
        curKey.cpu_sys_tenths = (int32_t)llround(snap.cpuSystemPercent * 10.0);
        curKey.mem_used_mb = snap.memUsedBytes / (1024ULL * 1024ULL);
        curKey.mem_active_mb = snap.memActiveBytes / (1024ULL * 1024ULL);
        curKey.mem_wired_mb = snap.memWiredBytes / (1024ULL * 1024ULL);
        curKey.mem_compressed_mb = snap.memCompressedBytes / (1024ULL * 1024ULL);
        curKey.disk_used_mb = snap.diskUsedBytes / (1024ULL * 1024ULL);
        curKey.process_count = (uint32_t)snap.processes.count;
        if (forceRefresh || pl_overview_visual_needs_redraw(&_lastSummaryKey, &curKey)) {
            _lastSummaryKey = curKey;
            _idleState.performed_redraws++;
            [self.summaryView setNeedsDisplay:YES];
        } else {
            _idleState.skipped_unchanged_redraws++;
        }
        if (self.cpuHistoryController) {
            [self.cpuHistoryController pushSampleFromSnapshot:snap];
        }
        [self _updateTableDiffOnly];
    }
}

#pragma mark - NSTableViewDataSource & Delegate

- (NSInteger)numberOfRowsInTableView:(NSTableView *)tableView {
    (void)tableView;
    return (NSInteger)self.displayedRows.count;
}

- (id)tableView:(NSTableView *)tableView
    objectValueForTableColumn:(NSTableColumn *)tableColumn
                          row:(NSInteger)row {
    if (row < 0 || (NSUInteger)row >= self.formattedRows.count) return @"";
    NSInteger colIdx = [[tableView tableColumns] indexOfObject:tableColumn];
    if (colIdx == NSNotFound) return @"";
    NSArray<NSString *> *vals = self.formattedRows[(NSUInteger)row];
    if ((NSUInteger)colIdx >= vals.count) return @"";
    return vals[(NSUInteger)colIdx];
}

- (void)tableView:(NSTableView *)tableView
  willDisplayCell:(id)cell
   forTableColumn:(NSTableColumn *)tableColumn
              row:(NSInteger)row {
    (void)tableColumn;
    if (![cell isKindOfClass:[NSTextFieldCell class]]) return;
    NSTextFieldCell *tc = (NSTextFieldCell *)cell;
    BOOL selected = ([tableView selectedRow] == row);
    NSColor *selText = self.theme.inactive ? self.theme.primaryText : [NSColor whiteColor];
    [tc setTextColor:selected ? selText : self.theme.primaryText];

    if ([cell isKindOfClass:[PLProcessNameCell class]]) {
        PLProcessNameCell *nc = (PLProcessNameCell *)cell;
        nc.darkMode = self.theme.dark;
        if (self.activeTab == PLTabNetwork) {
            nc.iconKind = PLRowIconNetwork;
        } else if (row >= 0 && (NSUInteger)row < self.displayedRows.count) {
            PLProcessInfo *p = self.displayedRows[(NSUInteger)row];
            NSString *lname = [p.name lowercaseString] ?: @"";
            if ([lname isEqualToString:@"pulse"]) {
                nc.iconKind = PLRowIconPulse;
            } else if ([lname isEqualToString:@"dock"] ||
                       [lname isEqualToString:@"systemuiserver"] ||
                       [lname isEqualToString:@"skylightserver"] ||
                       [lname isEqualToString:@"loginwindow"]) {
                nc.iconKind = PLRowIconSystemUI;
            } else if ([lname containsString:@"terminal"] || [lname containsString:@"alacritty"] ||
                       [lname containsString:@"atlas"] || [lname containsString:@"settings"] ||
                       [lname containsString:@"filer"] || [lname containsString:@"hexfiend"] ||
                       [lname containsString:@"installer"]) {
                nc.iconKind = PLRowIconApp;
            } else {
                nc.iconKind = PLRowIconNone;
            }
        }
    }
}

- (void)tableView:(NSTableView *)tableView sortDescriptorsDidChange:(NSArray<NSSortDescriptor *> *)oldDescriptors {
    (void)oldDescriptors;
    NSSortDescriptor *sd = [[tableView sortDescriptors] firstObject];
    if (sd.key.length > 0) {
        _sortKeyByTab[self.activeTab] = [sd.key copy];
        _sortAscByTab[self.activeTab] = sd.ascending;
        [self _savePreferencesForTab:self.activeTab];
        [self _updateHeaderSortIndicators];
        [self _updateTableDiffOnly];
    }
}

- (void)tableViewSelectionDidChange:(NSNotification *)notification {
    (void)notification;
    NSInteger r = [self.tableView selectedRow];
    if (r >= 0 && (NSUInteger)r < self.displayedRows.count) {
        if (self.activeTab == PLTabNetwork) {
            PLNetworkInterfaceInfo *ni = self.displayedRows[(NSUInteger)r];
            self.selectedInterface = ni.name;
        } else {
            PLProcessInfo *p = self.displayedRows[(NSUInteger)r];
            self.selectedPID = p.pid;
        }
    } else {
        if (self.activeTab == PLTabNetwork) self.selectedInterface = nil;
        else self.selectedPID = -1;
    }
    [self _updateToolbarButtonStates];
}

#pragma mark - User Actions (Tabs, Search, Quit/Force Quit, Inspector, CPU History)

- (void)selectTab:(PLTabIndex)tab {
    if (tab < PLTabCPU || tab > PLTabNetwork) return;
    self.activeTab = tab;
    self.tabBar.selectedSegment = tab;
    [self.tabBar setNeedsDisplay:YES];
    self.summaryView.activeTab = tab;
    [self _updateWindowTitle];
    [self _rebuildColumnsForActiveTab];
    /* Re-render from current snapshot; force a fresh sample if switching to a
     * tab whose scoped metrics (e.g. Disk or Processes) may have been skipped. */
    if (tab == PLTabDisk || (tab != PLTabNetwork && self.latestSnapshot.processes.count == 0)) {
        [self _sampleAndUpdateUIForce:YES];
    } else {
        [self _updateTableDiffOnly];
        [self.summaryView setNeedsDisplay:YES];
    }
}

- (void)onTabChanged:(id)sender {
    (void)sender;
    [self selectTab:(PLTabIndex)self.tabBar.selectedSegment];
}

- (void)onSearchChanged:(id)sender {
    (void)sender;
    [self _updateTableDiffOnly];
}

- (void)controlTextDidChange:(NSNotification *)notification {
    if ([notification object] == self.searchField) {
        [self _updateTableDiffOnly];
    }
}

- (void)onRefreshNow:(id)sender {
    (void)sender;
    [self _sampleAndUpdateUIForce:YES];
}

- (void)_confirmAndQuitProcess:(PLProcessInfo *)proc forceOnly:(BOOL)forceOnly {
    if (!proc || proc.pid <= 1 || proc.pid == getpid()) return;

    NSAlert *alert = [[NSAlert alloc] init];
    if (forceOnly) {
        alert.messageText = [NSString stringWithFormat:@"Are you sure you want to force quit \"%@\"?",
                             proc.name ?: @"this process"];
        alert.informativeText = [NSString stringWithFormat:@"PID %d (%@). Force quitting immediately terminates the process and unsaved data will be lost.",
                                 (int)proc.pid, proc.username ?: @""];
        [alert addButtonWithTitle:@"Force Quit"];
        [alert addButtonWithTitle:@"Cancel"];
        if ([alert runModal] != NSAlertFirstButtonReturn) return;

        NSString *err = nil;
        if (![PLMetricsCollector forceTerminateProcess:proc error:&err]) {
            NSAlert *e = [[NSAlert alloc] init];
            e.messageText = @"Could not force quit process";
            e.informativeText = err ?: @"Permission denied or process exited.";
            [e runModal];
        } else {
            [self _sampleAndUpdateUIForce:YES];
        }
        return;
    }

    alert.messageText = [NSString stringWithFormat:@"Are you sure you want to quit \"%@\"?",
                         proc.name ?: @"this process"];
    alert.informativeText = [NSString stringWithFormat:@"PID %d (%@). Unsaved changes may be lost.",
                             (int)proc.pid, proc.username ?: @""];
    [alert addButtonWithTitle:@"Quit"];
    [alert addButtonWithTitle:@"Force Quit"];
    [alert addButtonWithTitle:@"Cancel"];
    NSModalResponse resp = [alert runModal];

    NSString *err = nil;
    if (resp == NSAlertFirstButtonReturn) {
        if (![PLMetricsCollector terminateProcess:proc error:&err]) {
            NSAlert *e = [[NSAlert alloc] init];
            e.messageText = @"Could not quit process";
            e.informativeText = err ?: @"Permission denied or process exited.";
            [e runModal];
        } else {
            [self _sampleAndUpdateUIForce:YES];
        }
    } else if (resp == NSAlertSecondButtonReturn) {
        if (![PLMetricsCollector forceTerminateProcess:proc error:&err]) {
            NSAlert *e = [[NSAlert alloc] init];
            e.messageText = @"Could not force quit process";
            e.informativeText = err ?: @"Permission denied or process exited.";
            [e runModal];
        } else {
            [self _sampleAndUpdateUIForce:YES];
        }
    }
}

- (void)onQuitProcess:(id)sender {
    (void)sender;
    [self _confirmAndQuitProcess:[self _selectedProcess] forceOnly:NO];
}

- (void)onForceQuitProcess:(id)sender {
    (void)sender;
    [self _confirmAndQuitProcess:[self _selectedProcess] forceOnly:YES];
}

- (PLProcessInfo *)_processForPID:(pid_t)pid {
    for (PLProcessInfo *p in self.latestSnapshot.processes) {
        if (p.pid == pid) return p;
    }
    return nil;
}

- (NSString *)_parentNameForProcess:(PLProcessInfo *)proc {
    if (!proc) return nil;
    PLProcessInfo *parent = [self _processForPID:proc.ppid];
    return parent ? parent.name : (proc.ppid == 0 ? @"kernel_task" : nil);
}

- (void)_refreshOpenInspectors {
    if (self.inspectorsByPID.count == 0) return;
    for (NSNumber *pidKey in [self.inspectorsByPID allKeys]) {
        PLInspectorWindowController *ic = self.inspectorsByPID[pidKey];
        PLProcessInfo *p = [self _processForPID:(pid_t)pidKey.intValue];
        [ic updateWithProcess:p parentName:[self _parentNameForProcess:p]];
    }
}

- (void)_openInspectorForPID:(pid_t)pid {
    PLProcessInfo *proc = [self _processForPID:pid];
    if (!proc) return;
    NSNumber *key = @(pid);
    PLInspectorWindowController *existing = self.inspectorsByPID[key];
    if (existing) {
        [existing updateWithProcess:proc parentName:[self _parentNameForProcess:proc]];
        [existing showWindow];
        return;
    }

    __weak PLAppController *weakSelf = self;
    PLInspectorWindowController *ic = [[PLInspectorWindowController alloc]
        initWithProcess:proc
             parentName:[self _parentNameForProcess:proc]
                  theme:self.theme];
    ic.onInspectParentPID = ^(pid_t parentPID) {
        [weakSelf _openInspectorForPID:parentPID];
    };
    ic.onQuitProcess = ^(PLProcessInfo *targetProc) {
        [weakSelf _confirmAndQuitProcess:targetProc forceOnly:NO];
    };
    ic.onWindowClosed = ^(pid_t closedPID) {
        [weakSelf.inspectorsByPID removeObjectForKey:@(closedPID)];
    };
    self.inspectorsByPID[key] = ic;
    [ic showWindow];
}

- (void)onInspectProcess:(id)sender {
    (void)sender;
    PLProcessInfo *sel = [self _selectedProcess];
    if (sel) {
        [self _openInspectorForPID:sel.pid];
    }
}

- (void)onShowCPUHistory:(id)sender {
    (void)sender;
    if (!self.cpuHistoryController) {
        NSUInteger cores = self.latestSnapshot.cpuCoreCount ?: 2;
        self.cpuHistoryController = [[PLCPUHistoryWindowController alloc] initWithCoreCount:cores
                                                                                      theme:self.theme];
    }
    [self.cpuHistoryController showWindow];
}

- (void)selectFilterAll:(id)sender {
    (void)sender;
    self.processFilter = PLFilterAllProcesses;
    [self _updateWindowTitle];
    [self _updateTableDiffOnly];
}

- (void)selectFilterMy:(id)sender {
    (void)sender;
    self.processFilter = PLFilterMyProcesses;
    [self _updateWindowTitle];
    [self _updateTableDiffOnly];
}

- (void)selectFilterSystem:(id)sender {
    (void)sender;
    self.processFilter = PLFilterSystemProcesses;
    [self _updateWindowTitle];
    [self _updateTableDiffOnly];
}

- (void)setFreq1s:(id)sender {
    (void)sender;
    self.refreshInterval = 1.0;
    [self _stopRefreshTimer];
    [self _startRefreshTimer];
}

- (void)setFreq2s:(id)sender {
    (void)sender;
    self.refreshInterval = 2.0;
    [self _stopRefreshTimer];
    [self _startRefreshTimer];
}

- (void)setFreq5s:(id)sender {
    (void)sender;
    self.refreshInterval = 5.0;
    [self _stopRefreshTimer];
    [self _startRefreshTimer];
}

- (void)onActionsMenu:(id)sender {
    (void)sender;
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Actions"];
    PLProcessInfo *sel = [self _selectedProcess];
    BOOL canQuit = (sel != nil && sel.pid > 1 && sel.pid != getpid());

    NSMenuItem *qItem = [menu addItemWithTitle:@"Quit Process..."
                                        action:canQuit ? @selector(onQuitProcess:) : NULL
                                 keyEquivalent:@""];
    [qItem setTarget:self];
    NSMenuItem *fqItem = [menu addItemWithTitle:@"Force Quit Process..."
                                         action:canQuit ? @selector(onForceQuitProcess:) : NULL
                                  keyEquivalent:@""];
    [fqItem setTarget:self];
    NSMenuItem *iItem = [menu addItemWithTitle:@"Inspect Process"
                                        action:sel ? @selector(onInspectProcess:) : NULL
                                 keyEquivalent:@""];
    [iItem setTarget:self];

    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *fAll = [menu addItemWithTitle:@"All Processes" action:@selector(selectFilterAll:) keyEquivalent:@""];
    [fAll setTarget:self];
    [fAll setState:(self.processFilter == PLFilterAllProcesses) ? NSControlStateValueOn : NSControlStateValueOff];
    NSMenuItem *fMy = [menu addItemWithTitle:@"My Processes" action:@selector(selectFilterMy:) keyEquivalent:@""];
    [fMy setTarget:self];
    [fMy setState:(self.processFilter == PLFilterMyProcesses) ? NSControlStateValueOn : NSControlStateValueOff];
    NSMenuItem *fSys = [menu addItemWithTitle:@"System Processes" action:@selector(selectFilterSystem:) keyEquivalent:@""];
    [fSys setTarget:self];
    [fSys setState:(self.processFilter == PLFilterSystemProcesses) ? NSControlStateValueOn : NSControlStateValueOff];

    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *r1 = [menu addItemWithTitle:@"Update Often (1 s)" action:@selector(setFreq1s:) keyEquivalent:@""];
    [r1 setTarget:self];
    [r1 setState:(self.refreshInterval <= 1.1) ? NSControlStateValueOn : NSControlStateValueOff];
    NSMenuItem *r2 = [menu addItemWithTitle:@"Update Normal (2 s)" action:@selector(setFreq2s:) keyEquivalent:@""];
    [r2 setTarget:self];
    [r2 setState:(self.refreshInterval > 1.1 && self.refreshInterval < 3.0) ? NSControlStateValueOn : NSControlStateValueOff];
    NSMenuItem *r5 = [menu addItemWithTitle:@"Update Less Often (5 s)" action:@selector(setFreq5s:) keyEquivalent:@""];
    [r5 setTarget:self];
    [r5 setState:(self.refreshInterval >= 3.0) ? NSControlStateValueOn : NSControlStateValueOff];

    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(0.0, -4.0) inView:self.actionsButton];
}

#pragma mark - NSWindowDelegate & NSApplicationDelegate

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    [self _layoutSubviews];
}

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    [self _refreshThemeIfNeeded];
    BOOL hasWin = (self.window != nil);
    BOOL visible = hasWin && [self.window isVisible] && ![self _windowIsOccluded];
    BOOL mini = hasWin && [self.window isMiniaturized];
    if (pl_idle_window_is_drawable(hasWin, visible, mini)) {
        [self _stopRefreshTimer];
        [self _startRefreshTimer];
        if (pl_idle_consume_deferred_on_reveal(&_idleState, hasWin, visible, mini)) {
            [self _sampleAndUpdateUIForce:YES];
        }
    }
}

- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    [self _refreshThemeIfNeeded];
    [self _rescheduleRefreshTimerIfRunning];
}

- (void)windowDidChangeOcclusionState:(NSNotification *)notification {
    (void)notification;
    BOOL hasWin = (self.window != nil);
    BOOL visible = hasWin && [self.window isVisible] && (!NSApp || ![NSApp isHidden]);
    BOOL mini = hasWin && [self.window isMiniaturized];
    BOOL occluded = [self _windowIsOccluded];
    if (!pl_idle_window_is_visible_and_unoccluded(hasWin, visible, mini, occluded)) {
        [self _stopRefreshTimer];
        _idleState.deferred_refresh = true;
    } else {
        [self _startRefreshTimer];
        if (pl_idle_consume_deferred_on_reveal(&_idleState, hasWin, visible, mini)) {
            [self _sampleAndUpdateUIForce:YES];
        }
    }
}

- (void)applicationDidBecomeActive:(NSNotification *)notification {
    (void)notification;
    BOOL hasWin = (self.window != nil);
    BOOL visible = hasWin && [self.window isVisible] && (!NSApp || ![NSApp isHidden]) &&
                   ![self _windowIsOccluded];
    BOOL mini = hasWin && [self.window isMiniaturized];
    if (pl_idle_window_is_drawable(hasWin, visible, mini)) {
        [self _stopRefreshTimer];
        [self _startRefreshTimer];
        if (pl_idle_consume_deferred_on_reveal(&_idleState, hasWin, visible, mini)) {
            [self _sampleAndUpdateUIForce:YES];
        }
    }
}

- (void)applicationDidResignActive:(NSNotification *)notification {
    (void)notification;
    [self _rescheduleRefreshTimerIfRunning];
}

- (void)windowDidMiniaturize:(NSNotification *)notification {
    (void)notification;
    [self _stopRefreshTimer];
    _idleState.deferred_refresh = true;
}

- (void)windowDidDeminiaturize:(NSNotification *)notification {
    (void)notification;
    [self _startRefreshTimer];
    [self _sampleAndUpdateUIForce:YES];
}

- (void)windowWillClose:(NSNotification *)notification {
    (void)notification;
    [self _stopRefreshTimer];
}

- (void)applicationDidHide:(NSNotification *)notification {
    (void)notification;
    [self _stopRefreshTimer];
    _idleState.deferred_refresh = true;
}

- (void)applicationDidUnhide:(NSNotification *)notification {
    (void)notification;
    [self _startRefreshTimer];
    [self _sampleAndUpdateUIForce:YES];
}

- (void)_scheduleCoalescedThemeRefresh {
    if (atomic_exchange(&_themeRefreshPending, true)) {
        return; /* already queued for this theme change */
    }
    dispatch_async(dispatch_get_main_queue(), ^{
        atomic_store(&self->_themeRefreshPending, false);
        [PLTheme invalidateThemeCache];
        [self _refreshThemeIfNeeded];
    });
}

- (void)_onSystemThemeChanged:(NSNotification *)notification {
    (void)notification;
    [self _scheduleCoalescedThemeRefresh];
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [self _setupMainMenu];
    [self _buildWindow];

    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(_onSystemThemeChanged:)
               name:@"AppleInterfaceThemeChangedNotification"
             object:nil];

    __weak PLAppController *weakSelf = self;
    int token = -1;
    uint32_t st = notify_register_dispatch(
        "org.edenos.harmony.themeChanged", &token, dispatch_get_main_queue(), ^(int t) {
            (void)t;
            [weakSelf _scheduleCoalescedThemeRefresh];
        });
    if (st == NOTIFY_STATUS_OK) {
        _harmonyNotifyToken = token;
    }

    /* Initial baseline snapshot without blocking main thread with usleep */
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
    if (self.forcedInactive) {
        [self.window orderFrontRegardless];
    } else {
        [self.window makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
    }
    [self _startRefreshTimer];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end

#pragma mark - Self-Test

static int PLRunSelfTest(void) {
    @autoreleasepool {
        @try {
        int fails = 0;
        PLMetricsCollector *collector = [[PLMetricsCollector alloc] init];
        PLSystemSnapshot *snap1 = [collector collectSnapshotForScope:PLMetricScopeAll];
        usleep(120000);
        PLSystemSnapshot *snap = [collector collectSnapshotForScope:PLMetricScopeAll];
        (void)snap1;

        int cpuOk = snap.cpuOK ? 1 : 0;
        int memOk = (snap.memOK && snap.memTotalBytes > 0) ? 1 : 0;
        int diskOk = (snap.diskOK && snap.diskTotalBytes > 0) ? 1 : 0;
        int netOk = snap.netOK ? 1 : 0;
        int procsCount = (int)snap.processes.count;
        int procMetricsOk = (procsCount >= 5 && snap.totalThreadCount >= (NSUInteger)procsCount) ? 1 : 0;

        /* Root process memory check when running as non-root user (e.g. eden) */
        int rootProcMemOk = 1;
        if (geteuid() != 0) {
            rootProcMemOk = 0;
            for (PLProcessInfo *p in snap.processes) {
                if (p.uid == 0 && p.pid > 0 && (p.hasTaskInfo || p.hasRusage) &&
                    (p.rssBytes > 0 || p.physFootprintBytes > 0)) {
                    rootProcMemOk = 1;
                    break;
                }
            }
        }

        /* Verify Quit & Force Quit guardrails on PID 1 and self */
        NSString *err = nil;
        BOOL guardOk = ![PLMetricsCollector terminateProcessWithPID:1 error:&err] &&
                       ![PLMetricsCollector forceTerminateProcessWithPID:getpid() error:&err];

        [NSApplication sharedApplication];
        PLAppController *ctrl = [[PLAppController alloc] init];
        ctrl.disablePersistence = YES;
        [ctrl _buildWindow];
        ctrl.latestSnapshot = snap;
        [ctrl.summaryView pushSampleFromSnapshot:snap];
        ctrl.summaryView.snapshot = snap;
        [ctrl.window orderFrontRegardless];

        int fiveTabsOk = 1;
        for (int t = PLTabCPU; t <= PLTabNetwork; t++) {
            [ctrl selectTab:(PLTabIndex)t];
            if (ctrl.tableView.numberOfColumns < 4) fiveTabsOk = 0;
            if (t != PLTabNetwork && ctrl.displayedRows.count < 5) fiveTabsOk = 0;
            if (t == PLTabNetwork && snap.netOK && ctrl.displayedRows.count == 0) fiveTabsOk = 0;
        }

        /* Sorting check via real sortDescriptorsDidChange: on CPU tab */
        [ctrl selectTab:PLTabCPU];
        [ctrl.tableView setSortDescriptors:@[ [NSSortDescriptor sortDescriptorWithKey:@"pid" ascending:YES] ]];
        int sortOk = 1;
        for (NSUInteger i = 1; i < ctrl.displayedRows.count; i++) {
            PLProcessInfo *a = ctrl.displayedRows[i - 1];
            PLProcessInfo *b = ctrl.displayedRows[i];
            if (a.pid > b.pid) { sortOk = 0; break; }
        }

        /* Real mouse drag on table header divider: must resize column AND NOT change sort */
        NSTableHeaderView *hdr = [ctrl.tableView headerView];
        NSTableColumn *col0 = [ctrl.tableView tableColumns].firstObject;
        CGFloat origW = col0.width;
        NSString *sortBeforeDrag = ctrl.tableView.sortDescriptors.firstObject.key;
        BOOL ascBeforeDrag = ctrl.tableView.sortDescriptors.firstObject.ascending;
        NSRect col0Hdr = [hdr headerRectOfColumn:0];
        NSPoint startPt = [hdr convertPoint:NSMakePoint(NSMaxX(col0Hdr), NSMidY(col0Hdr)) toView:nil];
        NSPoint dragPt = NSMakePoint(startPt.x + 42.0, startPt.y);
        NSEvent *downEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                             location:startPt
                                        modifierFlags:0
                                            timestamp:1.0
                                         windowNumber:ctrl.window.windowNumber
                                              context:nil
                                          eventNumber:1
                                           clickCount:1
                                             pressure:1.0];
        NSEvent *dragEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                             location:dragPt
                                        modifierFlags:0
                                            timestamp:1.05
                                         windowNumber:ctrl.window.windowNumber
                                              context:nil
                                          eventNumber:2
                                           clickCount:1
                                             pressure:1.0];
        NSEvent *upEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                                           location:dragPt
                                      modifierFlags:0
                                          timestamp:1.1
                                       windowNumber:ctrl.window.windowNumber
                                            context:nil
                                        eventNumber:3
                                         clickCount:1
                                           pressure:0.0];
        [NSApp postEvent:upEv atStart:YES];
        [NSApp postEvent:dragEv atStart:YES];
        [hdr mouseDown:downEv];
        BOOL sortUnchanged = [ctrl.tableView.sortDescriptors.firstObject.key isEqualToString:sortBeforeDrag] &&
                             (ctrl.tableView.sortDescriptors.firstObject.ascending == ascBeforeDrag);
        int colResizeOk = (fabs(col0.width - (origW + 42.0)) < 4.0 && sortUnchanged) ? 1 : 0;

        /* Hidden timer stop check */
        [ctrl _startRefreshTimer];
        BOOL timerWasRunning = (ctrl.refreshTimer != nil);
        [ctrl applicationDidHide:[NSNotification notificationWithName:NSApplicationDidHideNotification
                                                               object:NSApp]];
        int hiddenTimerStoppedOk = (timerWasRunning && ctrl.refreshTimer == nil) ? 1 : 0;

        /* Live theme switch check using real distributed notification + main run loop */
        [[NSDistributedNotificationCenter defaultCenter]
            addObserver:ctrl
               selector:@selector(_onSystemThemeChanged:)
                   name:@"AppleInterfaceThemeChangedNotification"
                 object:nil];
        NSString *tmpPlist =
            [NSTemporaryDirectory() stringByAppendingPathComponent:@"pulse-selftest-prefs.plist"];
        [@{@"AppleInterfaceStyle" : @"Dark"} writeToFile:tmpPlist atomically:YES];
        [PLTheme setTestGlobalPrefsPath:tmpPlist];
        [[NSDistributedNotificationCenter defaultCenter]
            postNotificationName:@"AppleInterfaceThemeChangedNotification"
                          object:nil
                        userInfo:nil
              deliverImmediately:YES];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.35]];
        BOOL darkSwitched = ctrl.theme.dark;

        [@{@"AppleInterfaceStyle" : @"Light"} writeToFile:tmpPlist atomically:YES];
        [[NSDistributedNotificationCenter defaultCenter]
            postNotificationName:@"AppleInterfaceThemeChangedNotification"
                          object:nil
                        userInfo:nil
              deliverImmediately:YES];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.35]];
        BOOL lightSwitched = !ctrl.theme.dark;
        [[NSDistributedNotificationCenter defaultCenter] removeObserver:ctrl];
        [[NSFileManager defaultManager] removeItemAtPath:tmpPlist error:nil];
        [PLTheme setTestGlobalPrefsPath:nil];
        int themeOk = (darkSwitched && lightSwitched) ? 1 : 0;

        /* Real geometric layout & no-occlusion checks at default and minimum window size */
        [ctrl.window setFrame:NSMakeRect(100, 100, kPLDefaultW, kPLDefaultH) display:YES];
        NSRect tbF = ctrl.toolbarView.frame;
        NSRect svF = ctrl.scrollView.frame;
        NSRect sumF = ctrl.summaryView.frame;
        NSRect cbF = ctrl.window.contentView.bounds;
        int layoutOk = (tbF.size.height >= 40.0 && svF.size.height >= 100.0 && sumF.size.height >= 80.0 &&
                        !NSIntersectsRect(tbF, svF) && !NSIntersectsRect(svF, sumF) &&
                        !NSIntersectsRect(tbF, sumF) &&
                        NSContainsRect(cbF, tbF) && NSContainsRect(cbF, svF) && NSContainsRect(cbF, sumF)) ? 1 : 0;

        [ctrl.window setFrame:NSMakeRect(100, 100, kPLMinW, kPLMinH) display:YES];
        NSRect tbMin = ctrl.toolbarView.frame;
        NSRect svMin = ctrl.scrollView.frame;
        NSRect sumMin = ctrl.summaryView.frame;
        NSRect qBtnF = ctrl.quitButton.frame;
        NSRect tabF = ctrl.tabBar.frame;
        NSRect sfF = ctrl.searchField.frame;
        int resizeNoOcclusionOk = (!NSIntersectsRect(tbMin, svMin) && !NSIntersectsRect(svMin, sumMin) &&
                                   !NSIntersectsRect(qBtnF, tabF) && !NSIntersectsRect(tabF, sfF) &&
                                   svMin.size.height >= 120.0 && sfF.size.width >= 100.0) ? 1 : 0;

        /* Real WCAG contrast ratio check for selected row (Active & Inactive, Light & Dark >= 4.5:1) */
        PLTheme *lt = [PLTheme themeForDark:NO inactive:NO];
        PLTheme *dt = [PLTheme themeForDark:YES inactive:NO];
        PLTheme *ltInact = [PLTheme themeForDark:NO inactive:YES];
        PLTheme *dtInact = [PLTheme themeForDark:YES inactive:YES];
        double crLight = PLContrastRatio(lt.rowSelectedBg, [NSColor whiteColor]);
        double crDark = PLContrastRatio(dt.rowSelectedBg, [NSColor whiteColor]);
        double crLightInact = PLContrastRatio(ltInact.rowSelectedBg, ltInact.primaryText);
        double crDarkInact = PLContrastRatio(dtInact.rowSelectedBg, dtInact.primaryText);
        int contrastOk = (crLight >= 4.5 && crDark >= 4.5 &&
                          crLightInact >= 4.5 && crDarkInact >= 4.5) ? 1 : 0;

        /* 20 visible window resizes RSS flatness check */
        @autoreleasepool {
            [ctrl.window setFrame:NSMakeRect(100, 100, 760, 520) display:YES];
            [ctrl.window display];
            [ctrl.window flushWindow];
            [ctrl.window setFrame:NSMakeRect(100, 100, 1020, 700) display:YES];
            [ctrl.window display];
            [ctrl.window flushWindow];
        }
        uint64_t rssAfterFirst = PLCurrentRSSBytes();
        for (int i = 1; i <= 20; i++) {
            @autoreleasepool {
                CGFloat w = (i % 2 == 0) ? 1020.0 : 760.0;
                CGFloat h = (i % 2 == 0) ? 700.0 : 520.0;
                [ctrl.window setFrame:NSMakeRect(100, 100, w, h) display:YES];
                [ctrl.window display];
                [ctrl.window flushWindow];
            }
        }
        uint64_t rssAfter20 = PLCurrentRSSBytes();
        int64_t rssDelta = (int64_t)rssAfter20 - (int64_t)rssAfterFirst;
        int resizeFlatOk = (rssDelta <= (int64_t)(4 * 1024 * 1024)) ? 1 : 0;

        printf("CHECK PULSE_CPU_OK: %d\n", cpuOk);
        printf("CHECK PULSE_MEM_OK: %d\n", memOk);
        printf("CHECK PULSE_DISK_OK: %d\n", diskOk);
        printf("CHECK PULSE_NET_OK: %d\n", netOk);
        printf("CHECK PULSE_PROCS_COUNT: %d\n", procsCount);
        printf("CHECK PULSE_PROC_METRICS_OK: %d\n", procMetricsOk);
        printf("CHECK PULSE_ROOT_PROC_MEM_OK: %d\n", rootProcMemOk);
        printf("CHECK PULSE_PROCESSES_LAYOUT_OK: %d\n", layoutOk);
        printf("CHECK PULSE_RESIZE_NO_OCCLUSION_OK: %d\n", resizeNoOcclusionOk);
        printf("CHECK PULSE_SELECTED_ROW_CONTRAST_OK: %d (light=%.2f dark=%.2f light_inact=%.2f dark_inact=%.2f)\n",
               contrastOk, crLight, crDark, crLightInact, crDarkInact);
        printf("CHECK PULSE_LIVE_THEME_SWITCH_OK: %d\n", themeOk);
        printf("CHECK PULSE_FIVE_TABS_OK: %d\n", fiveTabsOk);
        printf("CHECK PULSE_TABLE_SORT_OK: %d\n", sortOk);
        printf("CHECK PULSE_COLUMN_RESIZE_OK: %d\n", colResizeOk);
        printf("CHECK PULSE_QUIT_GUARD_OK: %d\n", guardOk ? 1 : 0);
        printf("CHECK PULSE_HIDDEN_TIMER_STOPPED_OK: %d\n", hiddenTimerStoppedOk);
        printf("CHECK PULSE_RESIZE_20X_RSS_DELTA: %lld\n", (long long)rssDelta);
        printf("CHECK PULSE_RESIZE_20X_FLAT_RSS_OK: %d\n", resizeFlatOk);

        if (!cpuOk || !memOk || !diskOk || !netOk || !procMetricsOk || !rootProcMemOk ||
            !layoutOk || !resizeNoOcclusionOk || !contrastOk || !themeOk || !fiveTabsOk ||
            !sortOk || !colResizeOk || !guardOk || !hiddenTimerStoppedOk || !resizeFlatOk) {
            fails++;
        }

        printf("PULSE_SELF_TEST_RESULT=%s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
        fflush(stdout);
        return fails == 0 ? 0 : 1;
        } @catch (NSException *ex) {
            fprintf(stderr, "PULSE_SELFTEST_EXCEPTION: %s: %s\n",
                    ex.name ? ex.name.UTF8String : "(null)",
                    ex.reason ? ex.reason.UTF8String : "(null)");
            fflush(stderr);
            return 1;
        }
    }
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        PLTabIndex startTab = PLTabCPU;
        BOOL forcedAppearance = NO;
        BOOL forcedDark = NO;
        BOOL forcedInactive = NO;
        BOOL launchMinSize = NO;
        NSInteger initialSelectRow = -1;

        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--self-test") == 0) {
                return PLRunSelfTest();
            } else if (strcmp(argv[i], "--dark") == 0) {
                forcedAppearance = YES;
                forcedDark = YES;
            } else if (strcmp(argv[i], "--light") == 0) {
                forcedAppearance = YES;
                forcedDark = NO;
            } else if (strcmp(argv[i], "--inactive") == 0) {
                forcedInactive = YES;
            } else if (strcmp(argv[i], "--min-size") == 0) {
                launchMinSize = YES;
            } else if (strcmp(argv[i], "--select-row") == 0 && i + 1 < argc) {
                initialSelectRow = (NSInteger)strtol(argv[++i], NULL, 10);
            } else if (strcmp(argv[i], "--tab") == 0 && i + 1 < argc) {
                const char *t = argv[++i];
                if (strcasecmp(t, "memory") == 0) startTab = PLTabMemory;
                else if (strcasecmp(t, "energy") == 0) startTab = PLTabEnergy;
                else if (strcasecmp(t, "disk") == 0) startTab = PLTabDisk;
                else if (strcasecmp(t, "network") == 0) startTab = PLTabNetwork;
                else startTab = PLTabCPU;
            }
        }

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        PLAppController *controller = [[PLAppController alloc] init];
        controller.activeTab = startTab;
        controller.forcedAppearance = forcedAppearance;
        controller.forcedDark = forcedDark;
        controller.forcedInactive = forcedInactive;
        controller.launchMinSize = launchMinSize;
        controller.initialSelectRow = initialSelectRow;
        [app setDelegate:controller];
        [app run];
    }
    return 0;
}
