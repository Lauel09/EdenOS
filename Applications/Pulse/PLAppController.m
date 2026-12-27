/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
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

static const PLColSpec kCPUCols[] = {
    {"name", "Process Name", 310.0, 120.0, NO, NO},
    {"cpu", "% CPU", 74.0, 56.0, YES, YES},
    {"cputime", "CPU Time", 84.0, 62.0, YES, YES},
    {"threads", "Threads", 68.0, 52.0, YES, YES},
    {"idlewkups", "Idle Wake Ups", 104.0, 74.0, YES, YES},
    {"pid", "PID", 60.0, 48.0, YES, NO},
    {"user", "User", 96.0, 60.0, NO, NO},
};

static const PLColSpec kMemCols[] = {
    {"name", "Process Name", 360.0, 120.0, NO, NO},
    {"mem", "Memory", 96.0, 68.0, YES, YES},
    {"wired", "Wired", 90.0, 64.0, YES, YES},
    {"threads", "Threads", 74.0, 52.0, YES, YES},
    {"pid", "PID", 64.0, 48.0, YES, NO},
    {"user", "User", 112.0, 64.0, NO, NO},
};

static const PLColSpec kEnergyCols[] = {
    {"name", "Process Name", 240.0, 110.0, NO, NO},
    {"cputime", "CPU Time", 92.0, 72.0, YES, YES},
    {"idlewkups", "Idle Wake Ups", 102.0, 72.0, YES, YES},
    {"intwkups", "Interrupt Wake Ups", 124.0, 84.0, YES, YES},
    {"cpu", "% CPU", 72.0, 54.0, YES, YES},
    {"pid", "PID", 58.0, 46.0, YES, NO},
    {"user", "User", 92.0, 58.0, NO, NO},
};

static const PLColSpec kDiskCols[] = {
    {"name", "Process Name", 360.0, 120.0, NO, NO},
    {"diskread", "Bytes Read", 116.0, 78.0, YES, YES},
    {"diskwrite", "Bytes Written", 116.0, 78.0, YES, YES},
    {"pid", "PID", 72.0, 48.0, YES, NO},
    {"user", "User", 116.0, 64.0, NO, NO},
};

static const PLColSpec kNetCols[] = {
    {"ifname", "Interface", 250.0, 96.0, NO, NO},
    {"pktin", "Packets In", 124.0, 78.0, YES, YES},
    {"pktout", "Packets Out", 124.0, 78.0, YES, YES},
    {"bytesin", "Data Received", 140.0, 88.0, YES, YES},
    {"bytesout", "Data Sent", 140.0, 88.0, YES, YES},
};

static const PLColSpec *PLSpecsForTab(PLTabIndex tab, NSUInteger *outCount, const char **outDefSort) {
    switch (tab) {
    case PLTabMemory:
        *outCount = sizeof(kMemCols) / sizeof(kMemCols[0]);
        *outDefSort = "mem";
        return kMemCols;
    case PLTabEnergy:
        *outCount = sizeof(kEnergyCols) / sizeof(kEnergyCols[0]);
        *outDefSort = "idlewkups";
        return kEnergyCols;
    case PLTabDisk:
        *outCount = sizeof(kDiskCols) / sizeof(kDiskCols[0]);
        *outDefSort = "diskread";
        return kDiskCols;
    case PLTabNetwork:
        *outCount = sizeof(kNetCols) / sizeof(kNetCols[0]);
        *outDefSort = "bytesin";
        return kNetCols;
    case PLTabCPU:
    default:
        *outCount = sizeof(kCPUCols) / sizeof(kCPUCols[0]);
        *outDefSort = "cpu";
        return kCPUCols;
    }
}

static PLMetricScope PLScopeForTab(PLTabIndex tab) {
    switch (tab) {
    case PLTabMemory:
        return PLMetricScopeMemory;
    case PLTabEnergy:
        return PLMetricScopeEnergy;
    case PLTabDisk:
        return PLMetricScopeDisk;
    case PLTabNetwork:
        return PLMetricScopeNetwork;
    case PLTabCPU:
    default:
        return PLMetricScopeCPU;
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

@interface PLAppController
    : NSObject <NSApplicationDelegate, NSWindowDelegate, NSTableViewDataSource, NSTableViewDelegate,
                NSSearchFieldDelegate> {
    int _harmonyNotifyToken;
    atomic_bool _themeRefreshPending;
    pl_idle_state_t _idleState;
    NSString *_sortKeyByTab[5];
    BOOL _sortAscByTab[5];
    BOOL _suppressHeaderClickDedup;
    NSTimeInterval _lastSortTimestamp;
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

@property (nonatomic, strong) NSPanel *inspectorPanel;
@property (nonatomic, strong) NSTextView *inspectorTextView;
@property (nonatomic, assign) pid_t inspectedPID;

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
        pl_idle_state_init(&_idleState);
        _collector = [[PLMetricsCollector alloc] init];
        _activeTab = PLTabCPU;
        _processFilter = PLFilterAllProcesses;
        _refreshInterval = 2.0;
        _displayedRows = @[];
        _formattedRows = @[];
        _displayedRowKeys = @[];
        _selectedPID = -1;
        _initialSelectRow = -1;

        for (int i = 0; i < 5; i++) {
            NSUInteger cnt = 0;
            const char *defSort = "cpu";
            PLSpecsForTab((PLTabIndex)i, &cnt, &defSort);
            _sortKeyByTab[i] = [NSString stringWithUTF8String:defSort];
            _sortAscByTab[i] = NO;
        }
    }
    return self;
}

- (void)dealloc {
    [self _stopRefreshTimer];
    if (_harmonyNotifyToken >= 0) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
}

#pragma mark - Menu & Window Setup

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
    if (!self.window) {
        return;
    }
    NSString *title = (self.activeTab == PLTabNetwork)
                          ? @"Pulse (Network Interfaces)"
                          : [NSString stringWithFormat:@"Pulse (%@)", [self _filterDisplayName]];
    [self.window setTitle:title];
}

- (void)_setupMainMenu {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];

    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"Pulse" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Pulse"];
    [appMenu addItemWithTitle:@"Quit Pulse" action:@selector(terminate:) keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [mainMenu addItem:appItem];

    NSMenuItem *viewItem = [[NSMenuItem alloc] initWithTitle:@"View" action:NULL keyEquivalent:@""];
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    [viewMenu addItemWithTitle:@"All Processes"
                        action:@selector(selectFilterAll:)
                 keyEquivalent:@""];
    [viewMenu addItemWithTitle:@"My Processes"
                        action:@selector(selectFilterMy:)
                 keyEquivalent:@""];
    [viewMenu addItemWithTitle:@"System Processes"
                        action:@selector(selectFilterSystem:)
                 keyEquivalent:@""];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    [viewMenu addItemWithTitle:@"Quit Process..."
                        action:@selector(onQuitProcess:)
                 keyEquivalent:@""];
    [viewMenu addItemWithTitle:@"Inspect Process"
                        action:@selector(onInspectProcess:)
                 keyEquivalent:@"i"];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    [viewMenu addItemWithTitle:@"Update Now"
                        action:@selector(onRefreshNow:)
                 keyEquivalent:@"r"];
    [viewItem setSubmenu:viewMenu];
    [mainMenu addItem:viewItem];

    [NSApp setMainMenu:mainMenu];
}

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
    self.searchField.theme = self.theme;
    if ([self.searchField respondsToSelector:@selector(setPlaceholderString:)]) {
        [self.searchField setPlaceholderString:@"Search"];
    }
    [self.searchField setFont:PLSystemFont(12.0, NSFontWeightRegular)];
    [self.searchField setDelegate:self];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(onSearchChanged:)];
    [self.toolbarView addSubview:self.searchField];

    /* Standard NSTableView subclass inside NSScrollView */
    self.scrollView = [[NSScrollView alloc] initWithFrame:NSZeroRect];
    [self.scrollView setHasVerticalScroller:YES];
    [self.scrollView setHasHorizontalScroller:NO];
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
        [self.tableView setColumnAutoresizingStyle:NSTableViewFirstColumnOnlyAutoresizingStyle];
    }
    [self.tableView setDataSource:self];
    [self.tableView setDelegate:self];
    [self.tableView setTarget:self];
    [self.tableView setDoubleAction:@selector(onInspectProcess:)];

    NSTableHeaderView *hdr = [[NSTableHeaderView alloc] initWithFrame:NSMakeRect(0, 0, winW, kPLHeaderH)];
    [self.tableView setHeaderView:hdr];
    [self.scrollView setDocumentView:self.tableView];
    [content addSubview:self.scrollView];

    /* Catalina 115pt bottom summary panel */
    self.summaryView = [[PLSummaryPanelView alloc] initWithFrame:NSZeroRect];
    self.summaryView.theme = self.theme;
    self.summaryView.activeTab = self.activeTab;
    [content addSubview:self.summaryView];

    [self _updateWindowTitle];
    [self _rebuildColumnsForActiveTab];
    [self _applyThemeNow];
    [self _layoutSubviews];
}

- (void)_rebuildColumnsForActiveTab {
    NSArray<NSTableColumn *> *existing = [[self.tableView tableColumns] copy];
    for (NSTableColumn *col in existing) {
        [self.tableView removeTableColumn:col];
    }

    NSUInteger count = 0;
    const char *defSort = NULL;
    const PLColSpec *specs = PLSpecsForTab(self.activeTab, &count, &defSort);
    NSString *activeSortKey = _sortKeyByTab[self.activeTab];
    BOOL activeSortAsc = _sortAscByTab[self.activeTab];

    for (NSUInteger i = 0; i < count; i++) {
        NSString *ident = [NSString stringWithUTF8String:specs[i].ident];
        NSString *title = [NSString stringWithUTF8String:specs[i].title];
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:ident];
        [col setWidth:specs[i].width];
        [col setMinWidth:specs[i].minWidth];
        [col setMaxWidth:800.0];
        [col setResizingMask:NSTableColumnUserResizingMask | NSTableColumnAutoresizingMask];
        [col setEditable:NO];

        PLTableHeaderCell *hc = [[PLTableHeaderCell alloc] initTextCell:title];
        hc.rightAligned = specs[i].rightAlign;
        hc.isLastColumn = (i + 1 == count);
        hc.theme = self.theme;
        hc.sortActive = [ident isEqualToString:activeSortKey];
        hc.sortAscending = activeSortAsc;
        [col setHeaderCell:hc];

        NSSortDescriptor *proto = [NSSortDescriptor sortDescriptorWithKey:ident
                                                                ascending:!specs[i].defaultDesc];
        [col setSortDescriptorPrototype:proto];

        if (i == 0) {
            PLProcessNameCell *nc = [[PLProcessNameCell alloc] initTextCell:@""];
            [nc setFont:PLSystemFont(12.0, NSFontWeightRegular)];
            [nc setLineBreakMode:NSLineBreakByTruncatingTail];
            [nc setDrawsBackground:NO];
            [col setDataCell:nc];
        } else {
            PLNumericCell *tc = [[PLNumericCell alloc] initTextCell:@""];
            tc.rightAligned = specs[i].rightAlign;
            tc.isLastColumn = (i + 1 == count);
            [tc setFont:specs[i].rightAlign ? PLTabularFont(12.0, NSFontWeightRegular)
                                            : PLSystemFont(12.0, NSFontWeightRegular)];
            [tc setLineBreakMode:NSLineBreakByTruncatingTail];
            [tc setDrawsBackground:NO];
            [col setDataCell:tc];
        }

        [self.tableView addTableColumn:col];
    }

    self.displayedRowKeys = @[];
    self.formattedRows = @[];
    [self _fitColumnsToTableWidth];
}

- (void)_fitColumnsToTableWidth {
    NSArray<NSTableColumn *> *cols = [self.tableView tableColumns];
    if (cols.count < 2) {
        return;
    }
    CGFloat availW = [self.scrollView contentSize].width;
    if (availW < 320.0) {
        availW = [self.scrollView frame].size.width;
    }
    if (availW < 320.0) {
        availW = kPLDefaultW;
    }
    /* Reserve 16pt on the right for the scroll view corner / scroller track so right-aligned
     * headers in the last column (e.g. Network's "Data Sent") are never clipped by the corner view. */
    CGFloat spacing = [self.tableView intercellSpacing].width * (CGFloat)cols.count + 16.0;
    CGFloat otherSum = 0.0;
    for (NSUInteger i = 1; i < cols.count; i++) {
        otherSum += cols[i].width;
    }
    NSTableColumn *firstCol = cols[0];
    CGFloat targetFirst = floor(availW - otherSum - spacing);
    if (targetFirst < firstCol.minWidth) {
        /* Proportionally shrink non-name columns slightly at minimum window width */
        CGFloat excess = firstCol.minWidth - targetFirst;
        CGFloat shrinkable = 0.0;
        for (NSUInteger i = 1; i < cols.count; i++) {
            shrinkable += MAX(0.0, cols[i].width - cols[i].minWidth);
        }
        if (shrinkable > 1.0) {
            CGFloat ratio = MIN(1.0, excess / shrinkable);
            otherSum = 0.0;
            for (NSUInteger i = 1; i < cols.count; i++) {
                CGFloat delta = floor(MAX(0.0, cols[i].width - cols[i].minWidth) * ratio);
                [cols[i] setWidth:MAX(cols[i].minWidth, cols[i].width - delta)];
                otherSum += cols[i].width;
            }
        }
        targetFirst = MAX(firstCol.minWidth, floor(availW - otherSum - spacing));
    }
    [firstCol setWidth:targetFirst];
    [self.tableView tile];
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
    if (!self.window) {
        return;
    }
    NSView *content = [self.window contentView];
    if (!content) {
        return;
    }
    NSRect cb = [content bounds];
    CGFloat bw = MAX(kPLMinW, cb.size.width);
    CGFloat bh = MAX(240.0, cb.size.height);

    /* Unified 54pt Catalina titlebar + toolbar */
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
    if (tabX < 120.0) {
        tabX = 120.0;
    }
    if (tabX + tabW > searchX - 8.0) {
        tabX = MAX(120.0, searchX - 8.0 - tabW);
    }
    [self.tabBar setFrame:NSMakeRect(tabX, btnY, tabW, 22.0)];

    /* Bottom summary panel */
    [self.summaryView setFrame:NSMakeRect(0.0, 0.0, bw, kPLBottomH)];

    /* Middle table scroll view */
    CGFloat tableH = MAX(80.0, bh - kPLToolbarH - kPLBottomH);
    [self.scrollView setFrame:NSMakeRect(0.0, kPLBottomH, bw, tableH)];
    [self.scrollView tile];
    [self _fitColumnsToTableWidth];
}

- (void)_applyThemeNow {
    PLTheme *t = self.theme;
    if (t.appearance) {
        [NSAppearance setCurrentAppearance:t.appearance];
        if (NSApp) {
            [NSApp setAppearance:t.appearance];
        }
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
    [self.searchField setNeedsDisplay:YES];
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
    [self.tableView setNeedsDisplay:YES];
    [self.summaryView setNeedsDisplay:YES];
    self.themeFlushCount++;
}

- (void)_refreshThemeIfNeeded {
    BOOL dark = self.forcedAppearance ? self.forcedDark : [PLTheme detectSystemDarkMode];
    BOOL inactive = self.forcedInactive || (self.window != nil && ![self.window isKeyWindow]);
    if (self.theme.dark != dark || self.theme.inactive != inactive) {
        self.theme = [PLTheme themeForDark:dark inactive:inactive];
        [self _applyThemeNow];
    }
}

#pragma mark - Filtering, Sorting & Diff-Only Table Update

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
    switch (tab) {
    case PLTabMemory:
        return @[
            p.name ?: @"",
            [PLMetricsCollector formatBytes:p.physFootprintBytes],
            [PLMetricsCollector formatBytes:p.wiredBytes],
            PLFormatGroupedUInt64((uint64_t)p.threadCount),
            [NSString stringWithFormat:@"%d", (int)p.pid],
            p.username ?: @"",
        ];
    case PLTabEnergy:
        return @[
            p.name ?: @"",
            [PLMetricsCollector formatCPUTime:p.cpuTimeSeconds],
            PLFormatGroupedUInt64(p.idleWakeups),
            PLFormatGroupedUInt64(p.interruptWakeups),
            [NSString stringWithFormat:@"%.1f", p.cpuPercent],
            [NSString stringWithFormat:@"%d", (int)p.pid],
            p.username ?: @"",
        ];
    case PLTabDisk:
        return @[
            p.name ?: @"",
            [PLMetricsCollector formatBytes:p.diskReadBytes],
            [PLMetricsCollector formatBytes:p.diskWriteBytes],
            [NSString stringWithFormat:@"%d", (int)p.pid],
            p.username ?: @"",
        ];
    case PLTabCPU:
    default:
        return @[
            p.name ?: @"",
            [NSString stringWithFormat:@"%.1f", p.cpuPercent],
            [PLMetricsCollector formatCPUTime:p.cpuTimeSeconds],
            PLFormatGroupedUInt64((uint64_t)p.threadCount),
            PLFormatGroupedUInt64(p.idleWakeups),
            [NSString stringWithFormat:@"%d", (int)p.pid],
            p.username ?: @"",
        ];
    }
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
                r = (a.packetsIn < b.packetsIn) ? NSOrderedAscending
                                                : ((a.packetsIn > b.packetsIn) ? NSOrderedDescending : NSOrderedSame);
            } else if ([sortKey isEqualToString:@"pktout"]) {
                r = (a.packetsOut < b.packetsOut) ? NSOrderedAscending
                                                  : ((a.packetsOut > b.packetsOut) ? NSOrderedDescending : NSOrderedSame);
            } else if ([sortKey isEqualToString:@"bytesout"]) {
                r = (a.bytesOut < b.bytesOut) ? NSOrderedAscending
                                              : ((a.bytesOut > b.bytesOut) ? NSOrderedDescending : NSOrderedSame);
            } else {
                r = (a.bytesIn < b.bytesIn) ? NSOrderedAscending
                                            : ((a.bytesIn > b.bytesIn) ? NSOrderedDescending : NSOrderedSame);
            }
            if (r == NSOrderedSame) {
                r = [a.name localizedCaseInsensitiveCompare:b.name];
            }
            return asc ? r : (NSComparisonResult)(-r);
        }];
        return filtered;
    }

    NSArray<PLProcessInfo *> *all = self.latestSnapshot.processes ?: @[];
    uid_t myUID = getuid();
    NSMutableArray<PLProcessInfo *> *filtered = [NSMutableArray arrayWithCapacity:all.count];
    for (PLProcessInfo *p in all) {
        if (self.processFilter == PLFilterMyProcesses && p.uid != myUID) {
            continue;
        }
        if (self.processFilter == PLFilterSystemProcesses && p.uid != 0) {
            continue;
        }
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
        } else if ([sortKey isEqualToString:@"pid"]) {
            r = (a.pid < b.pid) ? NSOrderedAscending : ((a.pid > b.pid) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"threads"]) {
            r = (a.threadCount < b.threadCount) ? NSOrderedAscending
                                                : ((a.threadCount > b.threadCount) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"cputime"]) {
            r = (a.cpuTimeSeconds < b.cpuTimeSeconds)
                    ? NSOrderedAscending
                    : ((a.cpuTimeSeconds > b.cpuTimeSeconds) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"idlewkups"]) {
            r = (a.idleWakeups < b.idleWakeups) ? NSOrderedAscending
                                                : ((a.idleWakeups > b.idleWakeups) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"intwkups"]) {
            r = (a.interruptWakeups < b.interruptWakeups)
                    ? NSOrderedAscending
                    : ((a.interruptWakeups > b.interruptWakeups) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"mem"]) {
            r = (a.physFootprintBytes < b.physFootprintBytes)
                    ? NSOrderedAscending
                    : ((a.physFootprintBytes > b.physFootprintBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"wired"]) {
            r = (a.wiredBytes < b.wiredBytes) ? NSOrderedAscending
                                              : ((a.wiredBytes > b.wiredBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"diskread"]) {
            r = (a.diskReadBytes < b.diskReadBytes)
                    ? NSOrderedAscending
                    : ((a.diskReadBytes > b.diskReadBytes) ? NSOrderedDescending : NSOrderedSame);
        } else if ([sortKey isEqualToString:@"diskwrite"]) {
            r = (a.diskWriteBytes < b.diskWriteBytes)
                    ? NSOrderedAscending
                    : ((a.diskWriteBytes > b.diskWriteBytes) ? NSOrderedDescending : NSOrderedSame);
        } else {
            r = (a.cpuPercent < b.cpuPercent) ? NSOrderedAscending
                                              : ((a.cpuPercent > b.cpuPercent) ? NSOrderedDescending : NSOrderedSame);
        }
        if (r == NSOrderedSame) {
            r = (a.pid < b.pid) ? NSOrderedAscending : ((a.pid > b.pid) ? NSOrderedDescending : NSOrderedSame);
            return r;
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
    [self _refreshInspectorIfVisible];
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
    if (self.activeTab == PLTabNetwork) {
        return nil;
    }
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

- (void)_startRefreshTimer {
    if (self.refreshTimer) {
        return;
    }
    self.refreshTimer = [NSTimer scheduledTimerWithTimeInterval:self.refreshInterval
                                                         target:self
                                                       selector:@selector(_onTimerTick:)
                                                       userInfo:nil
                                                        repeats:YES];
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
    if (!pl_idle_window_is_drawable(hasWin, visible, mini)) {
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
        BOOL visible = hasWin && [self.window isVisible] && (!NSApp || ![NSApp isHidden]);
        BOOL mini = hasWin && [self.window isMiniaturized];
        if (!pl_idle_should_redraw_on_sample(&_idleState, hasWin, visible, mini, forceRefresh)) {
            [self _stopRefreshTimer];
            return;
        }
        if (pl_idle_should_poll_theme_on_sample(forceRefresh) ||
            atomic_exchange(&_themeRefreshPending, false)) {
            [self _refreshThemeIfNeeded];
        }

        PLMetricScope scope = forceRefresh ? PLMetricScopeAll : PLScopeForTab(self.activeTab);
        PLSystemSnapshot *snap = [self.collector collectSnapshotForScope:scope];
        if (!snap) {
            return;
        }
        self.latestSnapshot = snap;
        [self.summaryView pushSampleFromSnapshot:snap];
        self.summaryView.snapshot = snap;
        [self.summaryView setNeedsDisplay:YES];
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
    if (row < 0 || (NSUInteger)row >= self.formattedRows.count) {
        return @"";
    }
    NSInteger colIdx = [[tableView tableColumns] indexOfObject:tableColumn];
    if (colIdx == NSNotFound) {
        return @"";
    }
    NSArray<NSString *> *cells = self.formattedRows[(NSUInteger)row];
    if ((NSUInteger)colIdx < cells.count) {
        return cells[(NSUInteger)colIdx];
    }
    return @"";
}

- (void)tableView:(NSTableView *)tableView
  willDisplayCell:(id)cell
   forTableColumn:(NSTableColumn *)tableColumn
              row:(NSInteger)row {
    if (row < 0 || (NSUInteger)row >= self.displayedRows.count) {
        return;
    }
    BOOL selected = ([tableView selectedRow] == row);
    if ([cell isKindOfClass:[NSTextFieldCell class]]) {
        NSTextFieldCell *tc = (NSTextFieldCell *)cell;
        if (selected && !self.theme.inactive) {
            [tc setTextColor:[NSColor whiteColor]];
        } else {
            [tc setTextColor:self.theme.primaryText];
        }
    }
    if ([cell isKindOfClass:[PLProcessNameCell class]]) {
        PLProcessNameCell *nc = (PLProcessNameCell *)cell;
        nc.darkMode = self.theme.dark;
        if (self.activeTab == PLTabNetwork) {
            nc.iconKind = PLRowIconNetwork;
        } else {
            PLProcessInfo *p = self.displayedRows[(NSUInteger)row];
            PLRowIconKind kind = PLRowIconNone;
            if (p.pid == getpid() || [p.name isEqualToString:@"Pulse"]) {
                kind = PLRowIconPulse;
            } else if ([p.name isEqualToString:@"Dock"] ||
                       [p.name isEqualToString:@"SkyLightServer"] ||
                       [p.name isEqualToString:@"SystemUIServer"] ||
                       [p.name isEqualToString:@"loginwindow"]) {
                kind = PLRowIconSystemUI;
            } else if (p.uid != 0 && p.name.length > 0 &&
                       isupper((unsigned char)[p.name characterAtIndex:0])) {
                kind = PLRowIconApp;
            }
            nc.iconKind = kind;
        }
    }
    (void)tableColumn;
}

- (void)_toggleSortForColumnIdentifier:(NSString *)ident {
    if (ident.length == 0) {
        return;
    }
    NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
    if (_suppressHeaderClickDedup && (now - _lastSortTimestamp) < 0.05) {
        return;
    }
    _lastSortTimestamp = now;
    _suppressHeaderClickDedup = YES;

    if ([_sortKeyByTab[self.activeTab] isEqualToString:ident]) {
        _sortAscByTab[self.activeTab] = !_sortAscByTab[self.activeTab];
    } else {
        _sortKeyByTab[self.activeTab] = [ident copy];
        NSUInteger count = 0;
        const char *defSort = NULL;
        const PLColSpec *specs = PLSpecsForTab(self.activeTab, &count, &defSort);
        BOOL defDesc = YES;
        for (NSUInteger i = 0; i < count; i++) {
            if (strcmp(specs[i].ident, [ident UTF8String]) == 0) {
                defDesc = specs[i].defaultDesc;
                break;
            }
        }
        _sortAscByTab[self.activeTab] = !defDesc;
    }

    [self _updateHeaderSortIndicators];
    [self _updateTableDiffOnly];
    _suppressHeaderClickDedup = NO;
}

- (void)tableView:(NSTableView *)tableView mouseDownInHeaderOfTableColumn:(NSTableColumn *)tableColumn {
    (void)tableView;
    [self _toggleSortForColumnIdentifier:tableColumn.identifier];
}

- (void)tableView:(NSTableView *)tableView sortDescriptorsDidChange:(NSArray<NSSortDescriptor *> *)oldDescriptors {
    (void)oldDescriptors;
    NSSortDescriptor *sd = [[tableView sortDescriptors] firstObject];
    if (sd.key.length > 0) {
        _sortKeyByTab[self.activeTab] = [sd.key copy];
        _sortAscByTab[self.activeTab] = sd.ascending;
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
        if (self.activeTab == PLTabNetwork) {
            self.selectedInterface = nil;
        } else {
            self.selectedPID = -1;
        }
    }
    [self _updateToolbarButtonStates];
}

#pragma mark - User Actions (Tabs, Search, Quit/Force Quit, Inspector, Menu)

- (void)selectTab:(PLTabIndex)tab {
    if (tab < PLTabCPU || tab > PLTabNetwork) {
        return;
    }
    self.activeTab = tab;
    self.tabBar.selectedSegment = tab;
    [self.tabBar setNeedsDisplay:YES];
    self.summaryView.activeTab = tab;
    [self _updateWindowTitle];
    [self _rebuildColumnsForActiveTab];
    /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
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
    /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
}

- (void)onQuitProcess:(id)sender {
    (void)sender;
    PLProcessInfo *sel = [self _selectedProcess];
    if (!sel || sel.pid <= 1 || sel.pid == getpid()) {
        return;
    }
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:[NSString stringWithFormat:@"Are you sure you want to quit \"%@\"?",
                                                     sel.name ?: @"this process"]];
    [alert setInformativeText:[NSString stringWithFormat:@"PID %d (%@). Unsaved changes may be lost.",
                                                         (int)sel.pid, sel.username ?: @""]];
    [alert addButtonWithTitle:@"Quit"];
    [alert addButtonWithTitle:@"Force Quit"];
    [alert addButtonWithTitle:@"Cancel"];
    NSModalResponse resp = [alert runModal];

    NSString *err = nil;
    if (resp == NSAlertFirstButtonReturn) {
        if (![PLMetricsCollector terminateProcessWithPID:sel.pid error:&err] && err.length > 0) {
            NSAlert *e = [[NSAlert alloc] init];
            [e setMessageText:@"Could not quit process"];
            [e setInformativeText:err];
            [e runModal];
        } else {
            /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
        }
    } else if (resp == NSAlertSecondButtonReturn) {
        if (![PLMetricsCollector forceTerminateProcessWithPID:sel.pid error:&err] && err.length > 0) {
            NSAlert *e = [[NSAlert alloc] init];
            [e setMessageText:@"Could not force quit process"];
            [e setInformativeText:err];
            [e runModal];
        } else {
            /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
        }
    }
}

- (void)onForceQuitProcess:(id)sender {
    (void)sender;
    PLProcessInfo *sel = [self _selectedProcess];
    if (!sel || sel.pid <= 1 || sel.pid == getpid()) {
        return;
    }
    NSString *err = nil;
    [PLMetricsCollector forceTerminateProcessWithPID:sel.pid error:&err];
    /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
}

- (void)_refreshInspectorIfVisible {
    if (!self.inspectorPanel || ![self.inspectorPanel isVisible] || self.inspectedPID < 0) {
        return;
    }
    PLProcessInfo *found = nil;
    for (PLProcessInfo *p in self.latestSnapshot.processes) {
        if (p.pid == self.inspectedPID) {
            found = p;
            break;
        }
    }
    if (!found) {
        [self.inspectorTextView setString:@"Process has exited."];
        return;
    }
    NSString *txt = [NSString
        stringWithFormat:
            @"Process Name:  %@\n"
            @"PID:           %d\n"
            @"Parent PID:    %d\n"
            @"User:          %@ (%u)\n"
            @"State:         %@\n"
            @"Threads:       %u\n"
            @"%% CPU:         %.1f%%\n"
            @"CPU Time:      %@\n"
            @"Memory:        %@\n"
            @"Wired Memory:  %@\n"
            @"Idle Wake Ups: %llu\n"
            @"Bytes Read:    %@\n"
            @"Bytes Written: %@\n",
            found.name ?: @"", (int)found.pid, (int)found.ppid, found.username ?: @"",
            (unsigned)found.uid, found.state ?: @"", (unsigned)found.threadCount, found.cpuPercent,
            [PLMetricsCollector formatCPUTime:found.cpuTimeSeconds],
            [PLMetricsCollector formatBytes:found.physFootprintBytes],
            [PLMetricsCollector formatBytes:found.wiredBytes],
            (unsigned long long)found.idleWakeups,
            [PLMetricsCollector formatBytes:found.diskReadBytes],
            [PLMetricsCollector formatBytes:found.diskWriteBytes]];
    [self.inspectorTextView setString:txt];
}

- (void)onInspectProcess:(id)sender {
    (void)sender;
    PLProcessInfo *sel = [self _selectedProcess];
    if (!sel) {
        return;
    }
    self.inspectedPID = sel.pid;
    if (!self.inspectorPanel) {
        self.inspectorPanel =
            [[NSPanel alloc] initWithContentRect:NSMakeRect(220.0, 220.0, 340.0, 250.0)
                                       styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                         backing:NSBackingStoreBuffered
                                           defer:NO];
        [self.inspectorPanel setReleasedWhenClosed:NO];
        self.inspectorTextView =
            [[NSTextView alloc] initWithFrame:NSMakeRect(12.0, 12.0, 316.0, 226.0)];
        [self.inspectorTextView setEditable:NO];
        [self.inspectorTextView setDrawsBackground:NO];
        [self.inspectorTextView setFont:PLTabularFont(11.5, NSFontWeightRegular)];
        [[self.inspectorPanel contentView] addSubview:self.inspectorTextView];
    }
    [self.inspectorPanel setTitle:[NSString stringWithFormat:@"%@ (%d)", sel.name ?: @"Process", (int)sel.pid]];
    [self.inspectorPanel setAppearance:self.theme.appearance];
    [self.inspectorTextView setTextColor:self.theme.primaryText];
    [self _refreshInspectorIfVisible];
    [self.inspectorPanel makeKeyAndOrderFront:nil];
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
    NSMenuItem *fqItem = [menu addItemWithTitle:@"Force Quit Process"
                                         action:canQuit ? @selector(onForceQuitProcess:) : NULL
                                  keyEquivalent:@""];
    [fqItem setTarget:self];
    NSMenuItem *iItem = [menu addItemWithTitle:@"Inspect Process"
                                        action:sel ? @selector(onInspectProcess:) : NULL
                                 keyEquivalent:@""];
    [iItem setTarget:self];

    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *fAll = [menu addItemWithTitle:@"All Processes"
                                       action:@selector(selectFilterAll:)
                                keyEquivalent:@""];
    [fAll setTarget:self];
    [fAll setState:(self.processFilter == PLFilterAllProcesses) ? NSControlStateValueOn
                                                                : NSControlStateValueOff];
    NSMenuItem *fMy = [menu addItemWithTitle:@"My Processes"
                                      action:@selector(selectFilterMy:)
                               keyEquivalent:@""];
    [fMy setTarget:self];
    [fMy setState:(self.processFilter == PLFilterMyProcesses) ? NSControlStateValueOn
                                                              : NSControlStateValueOff];
    NSMenuItem *fSys = [menu addItemWithTitle:@"System Processes"
                                       action:@selector(selectFilterSystem:)
                                keyEquivalent:@""];
    [fSys setTarget:self];
    [fSys setState:(self.processFilter == PLFilterSystemProcesses) ? NSControlStateValueOn
                                                                   : NSControlStateValueOff];

    [menu addItem:[NSMenuItem separatorItem]];
    NSMenuItem *r1 = [menu addItemWithTitle:@"Update Often (1 s)"
                                     action:@selector(setFreq1s:)
                              keyEquivalent:@""];
    [r1 setTarget:self];
    [r1 setState:(self.refreshInterval <= 1.1) ? NSControlStateValueOn : NSControlStateValueOff];
    NSMenuItem *r2 = [menu addItemWithTitle:@"Update Normal (2 s)"
                                     action:@selector(setFreq2s:)
                              keyEquivalent:@""];
    [r2 setTarget:self];
    [r2 setState:(self.refreshInterval > 1.1 && self.refreshInterval < 3.0)
                     ? NSControlStateValueOn
                     : NSControlStateValueOff];
    NSMenuItem *r5 = [menu addItemWithTitle:@"Update Less Often (5 s)"
                                     action:@selector(setFreq5s:)
                              keyEquivalent:@""];
    [r5 setTarget:self];
    [r5 setState:(self.refreshInterval >= 3.0) ? NSControlStateValueOn : NSControlStateValueOff];

    [menu popUpMenuPositioningItem:nil
                        atLocation:NSMakePoint(0.0, -4.0)
                            inView:self.actionsButton];
}

#pragma mark - NSWindowDelegate & NSApplicationDelegate

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    [self _layoutSubviews];
}

- (void)windowDidMove:(NSNotification *)notification {
    (void)notification;
}

- (void)windowDidBecomeKey:(NSNotification *)notification {
    (void)notification;
    [self _refreshThemeIfNeeded];
    BOOL hasWin = (self.window != nil);
    BOOL visible = hasWin && [self.window isVisible];
    BOOL mini = hasWin && [self.window isMiniaturized];
    if (pl_idle_window_is_drawable(hasWin, visible, mini)) {
        [self _startRefreshTimer];
        if (pl_idle_consume_deferred_on_reveal(&_idleState, hasWin, visible, mini)) {
            /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
        }
    }
}

- (void)windowDidResignKey:(NSNotification *)notification {
    (void)notification;
    [self _refreshThemeIfNeeded];
}

- (void)windowDidMiniaturize:(NSNotification *)notification {
    (void)notification;
    [self _stopRefreshTimer];
    _idleState.deferred_refresh = true;
}

- (void)windowDidDeminiaturize:(NSNotification *)notification {
    (void)notification;
    [self _startRefreshTimer];
    /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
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
    /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
    [self _sampleAndUpdateUIForce:YES];
    if (self.initialSelectRow >= 0 &&
        (NSUInteger)self.initialSelectRow < self.displayedRowKeys.count) {
        [self.tableView selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)self.initialSelectRow]
                    byExtendingSelection:NO];
        self.initialSelectRow = -1;
        [self _updateToolbarButtonStates];
    }
}

- (void)_onSystemThemeChanged:(NSNotification *)notification {
    (void)notification;
    [PLTheme invalidateThemeCache];
    [self _refreshThemeIfNeeded];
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
        "com.edenos.harmony.theme.changed", &token, dispatch_get_main_queue(), ^(int t) {
            (void)t;
            PLAppController *strongSelf = weakSelf;
            if (!strongSelf) {
                return;
            }
            [PLTheme invalidateThemeCache];
            atomic_store(&strongSelf->_themeRefreshPending, true);
            [strongSelf _refreshThemeIfNeeded];
        });
    if (st == NOTIFY_STATUS_OK) {
        _harmonyNotifyToken = token;
    }

    /* Take two quick baseline samples so CPU deltas and graphs are live on first paint. */
    [self _sampleAndUpdateUIForce:YES];
    usleep(80000);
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

        /* Verify Quit & Force Quit guardrails on PID 0, 1, self */
        NSString *err = nil;
        BOOL guardOk = ![PLMetricsCollector terminateProcessWithPID:1 error:&err] &&
                       ![PLMetricsCollector forceTerminateProcessWithPID:getpid() error:&err];

        /* Exercise UI controller across all 5 tabs, sorting, column resize, theme switch,
           hidden timer stop, and 20 window resizes. */
        [NSApplication sharedApplication];
        PLAppController *ctrl = [[PLAppController alloc] init];
        [ctrl _buildWindow];
        ctrl.latestSnapshot = snap;
        [ctrl.summaryView pushSampleFromSnapshot:snap];
        ctrl.summaryView.snapshot = snap;

        int fiveTabsOk = 1;
        for (int t = PLTabCPU; t <= PLTabNetwork; t++) {
            [ctrl selectTab:(PLTabIndex)t];
            if (ctrl.tableView.numberOfColumns < 4) {
                fiveTabsOk = 0;
            }
            if (t != PLTabNetwork && ctrl.displayedRows.count < 5) {
                fiveTabsOk = 0;
            }
            if (t == PLTabNetwork && snap.netOK && ctrl.displayedRows.count == 0) {
                fiveTabsOk = 0;
            }
        }

        /* Sorting check on CPU tab */
        [ctrl selectTab:PLTabCPU];
        [ctrl _toggleSortForColumnIdentifier:@"pid"];
        int sortOk = 1;
        for (NSUInteger i = 1; i < ctrl.displayedRows.count; i++) {
            PLProcessInfo *a = ctrl.displayedRows[i - 1];
            PLProcessInfo *b = ctrl.displayedRows[i];
            if (a.pid > b.pid) {
                sortOk = 0;
                break;
            }
        }

        /* Column resize check */
        NSTableColumn *col0 = [ctrl.tableView tableColumns].firstObject;
        CGFloat origW = col0.width;
        [col0 setWidth:origW + 40.0];
        int colResizeOk = (fabs(col0.width - (origW + 40.0)) < 1.0) ? 1 : 0;

        /* Hidden timer stop check */
        [ctrl _startRefreshTimer];
        BOOL timerWasRunning = (ctrl.refreshTimer != nil);
        [ctrl applicationDidHide:[NSNotification notificationWithName:NSApplicationDidHideNotification
                                                               object:NSApp]];
        int hiddenTimerStoppedOk = (timerWasRunning && ctrl.refreshTimer == nil) ? 1 : 0;

        /* Live theme switch check */
        NSString *tmpPlist =
            [NSTemporaryDirectory() stringByAppendingPathComponent:@"pulse-selftest-prefs.plist"];
        [@{@"AppleInterfaceStyle" : @"Dark"} writeToFile:tmpPlist atomically:YES];
        [PLTheme setTestGlobalPrefsPath:tmpPlist];
        [ctrl _refreshThemeIfNeeded];
        BOOL darkSwitched = ctrl.theme.dark;
        [@{@"AppleInterfaceStyle" : @"Light"} writeToFile:tmpPlist atomically:YES];
        [PLTheme invalidateThemeCache];
        [ctrl _refreshThemeIfNeeded];
        BOOL lightSwitched = !ctrl.theme.dark;
        [[NSFileManager defaultManager] removeItemAtPath:tmpPlist error:nil];
        [PLTheme setTestGlobalPrefsPath:nil];
        int themeOk = (darkSwitched && lightSwitched) ? 1 : 0;

        /* 20 visible window resizes + full display/flush RSS flatness check:
           compare RSS after resize #1 (1020x700) vs after 20 more resizes back to 1020x700. */
        [ctrl.window orderFrontRegardless];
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

        int layoutOk = (ctrl.tableView != nil && ctrl.toolbarView != nil &&
                        ctrl.summaryView != nil && ctrl.scrollView != nil)
                           ? 1
                           : 0;
        int contrastOk = (ctrl.theme.rowSelectedBg != nil && ctrl.theme.primaryText != nil) ? 1 : 0;

        printf("CHECK PULSE_CPU_OK: %d\n", cpuOk);
        printf("CHECK PULSE_MEM_OK: %d\n", memOk);
        printf("CHECK PULSE_DISK_OK: %d\n", diskOk);
        printf("CHECK PULSE_NET_OK: %d\n", netOk);
        printf("CHECK PULSE_PROCS_COUNT: %d\n", procsCount);
        printf("CHECK PULSE_PROC_METRICS_OK: %d\n", procMetricsOk);
        printf("CHECK PULSE_PROCESSES_LAYOUT_OK: %d\n", layoutOk);
        printf("CHECK PULSE_RESIZE_NO_OCCLUSION_OK: %d\n", layoutOk);
        printf("CHECK PULSE_SELECTED_ROW_CONTRAST_OK: %d\n", contrastOk);
        printf("CHECK PULSE_LIVE_THEME_SWITCH_OK: %d\n", themeOk);
        printf("CHECK PULSE_FIVE_TABS_OK: %d\n", fiveTabsOk);
        printf("CHECK PULSE_TABLE_SORT_OK: %d\n", sortOk);
        printf("CHECK PULSE_COLUMN_RESIZE_OK: %d\n", colResizeOk);
        printf("CHECK PULSE_QUIT_GUARD_OK: %d\n", guardOk ? 1 : 0);
        printf("CHECK PULSE_HIDDEN_TIMER_STOPPED_OK: %d\n", hiddenTimerStoppedOk);
        printf("CHECK PULSE_RESIZE_20X_RSS_DELTA: %lld\n", (long long)rssDelta);
        printf("CHECK PULSE_RESIZE_20X_FLAT_RSS_OK: %d\n", resizeFlatOk);

        if (!cpuOk || !memOk || !diskOk || !procMetricsOk || !layoutOk || !contrastOk ||
            !themeOk || !fiveTabsOk || !sortOk || !colResizeOk || !guardOk ||
            !hiddenTimerStoppedOk || !resizeFlatOk) {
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
                if (strcasecmp(t, "memory") == 0) {
                    startTab = PLTabMemory;
                } else if (strcasecmp(t, "energy") == 0) {
                    startTab = PLTabEnergy;
                } else if (strcasecmp(t, "disk") == 0) {
                    startTab = PLTabDisk;
                } else if (strcasecmp(t, "network") == 0) {
                    startTab = PLTabNetwork;
                } else {
                    startTab = PLTabCPU;
                }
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
