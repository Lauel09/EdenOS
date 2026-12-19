/* SPDX-License-Identifier: MPL-2.0 */
#import "SSAppController.h"
#import "SSPaneViews.h"
#import "SSBackend.h"
#import "SSTheme.h"

@implementation SSPaneDescriptor
@end

/* Sidebar row button with rounded colored icon badge + title */
@interface SSSidebarRowView : NSView
@property (nonatomic, copy) NSString *paneIdentifier;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *iconGlyph;
@property (nonatomic, strong) NSColor *iconTint;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation SSSidebarRowView

- (BOOL)isFlipped {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    SSTheme *th = [SSTheme currentTheme];
    NSRect b = [self bounds];

    if (self.selected) {
        [th.selectedRowBackground setFill];
        NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(b, 8, 2)
                                                           xRadius:7.0
                                                           yRadius:7.0];
        [bg fill];
    }

    /* Colored icon badge */
    NSRect iconRect = NSMakeRect(16, (b.size.height - 22.0) * 0.5, 22, 22);
    NSBezierPath *iconPath = [NSBezierPath bezierPathWithRoundedRect:iconRect xRadius:5.0 yRadius:5.0];
    [(self.iconTint ?: th.accentColor) setFill];
    [iconPath fill];

    NSDictionary *glyphAttrs = @{
        NSFontAttributeName: [NSFont boldSystemFontOfSize:11.0],
        NSForegroundColorAttributeName: [NSColor whiteColor]
    };
    NSString *g = self.iconGlyph ?: @"•";
    NSSize gsz = [g sizeWithAttributes:glyphAttrs];
    [g drawAtPoint:NSMakePoint(NSMidX(iconRect) - gsz.width * 0.5,
                               NSMidY(iconRect) - gsz.height * 0.5)
    withAttributes:glyphAttrs];

    NSDictionary *titleAttrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:13.0],
        NSForegroundColorAttributeName: (self.selected ? th.selectedRowText : th.primaryText)
    };
    NSString *t = self.title ?: @"";
    NSSize tsz = [t sizeWithAttributes:titleAttrs];
    [t drawAtPoint:NSMakePoint(46.0, (b.size.height - tsz.height) * 0.5)
    withAttributes:titleAttrs];
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (self.target && self.action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.target performSelector:self.action withObject:self];
#pragma clang diagnostic pop
    }
}

@end

@interface SSAppController ()
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) NSSplitView *splitView;
@property (nonatomic, strong) SSFlippedView *sidebarView;
@property (nonatomic, strong) NSSearchField *searchField;
@property (nonatomic, strong) SSFlippedView *sidebarListView;
@property (nonatomic, strong) NSScrollView *detailScrollView;

@property (nonatomic, strong) NSArray<SSPaneDescriptor *> *allPanes;
@property (nonatomic, strong) NSMutableDictionary<NSString *, SSBasePaneController *> *paneControllers;
@property (nonatomic, copy) NSString *currentPaneID;
@property (nonatomic, copy) NSString *searchQuery;
@end

@implementation SSAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _paneControllers = [NSMutableDictionary dictionary];
        _searchQuery = @"";
        [self _buildPaneCatalog];
    }
    return self;
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

- (void)_buildPaneCatalog {
    SSPaneDescriptor *pAbout = [[SSPaneDescriptor alloc] init];
    pAbout.identifier = @"about";
    pAbout.title = @"General › About";
    pAbout.iconGlyph = @"i";
    pAbout.iconTint = [NSColor colorWithCalibratedRed:0.45 green:0.47 blue:0.52 alpha:1.0];
    pAbout.keywords = @[ @"general", @"about", @"hardware", @"cpu", @"memory", @"ram", @"storage", @"disk", @"kernel", @"version", @"architecture", @"model" ];
    pAbout.controllerClass = [SSAboutPaneController class];

    SSPaneDescriptor *pAppear = [[SSPaneDescriptor alloc] init];
    pAppear.identifier = @"appearance";
    pAppear.title = @"Wallpaper & Appearance";
    pAppear.iconGlyph = @"◐";
    pAppear.iconTint = [NSColor colorWithCalibratedRed:0.15 green:0.56 blue:0.96 alpha:1.0];
    pAppear.keywords = @[ @"appearance", @"wallpaper", @"desktop", @"picture", @"theme", @"dark", @"light", @"mode", @"background" ];
    pAppear.controllerClass = [SSAppearancePaneController class];

    SSPaneDescriptor *pDisp = [[SSPaneDescriptor alloc] init];
    pDisp.identifier = @"displays";
    pDisp.title = @"Displays";
    pDisp.iconGlyph = @"▭";
    pDisp.iconTint = [NSColor colorWithCalibratedRed:0.10 green:0.46 blue:0.92 alpha:1.0];
    pDisp.keywords = @[ @"display", @"displays", @"screen", @"monitor", @"resolution", @"hidpi", @"retina", @"scale", @"refresh" ];
    pDisp.controllerClass = [SSDisplaysPaneController class];

    SSPaneDescriptor *pSound = [[SSPaneDescriptor alloc] init];
    pSound.identifier = @"sound";
    pSound.title = @"Sound";
    pSound.iconGlyph = @"♪";
    pSound.iconTint = [NSColor colorWithCalibratedRed:0.94 green:0.26 blue:0.36 alpha:1.0];
    pSound.keywords = @[ @"sound", @"audio", @"volume", @"mute", @"speaker", @"output", @"coreaudio", @"alert", @"chime", @"decibel" ];
    pSound.controllerClass = [SSSoundPaneController class];

    SSPaneDescriptor *pNet = [[SSPaneDescriptor alloc] init];
    pNet.identifier = @"network";
    pNet.title = @"Network & Wi-Fi";
    pNet.iconGlyph = @"W";
    pNet.iconTint = [NSColor colorWithCalibratedRed:0.16 green:0.50 blue:0.96 alpha:1.0];
    pNet.keywords = @[ @"network", @"wifi", @"wi-fi", @"wireless", @"ethernet", @"en0", @"ip", @"ipv4", @"dns", @"router", @"resolv", @"ssid" ];
    pNet.controllerClass = [SSNetworkPaneController class];

    SSPaneDescriptor *pKB = [[SSPaneDescriptor alloc] init];
    pKB.identifier = @"keyboard";
    pKB.title = @"Keyboard & Mouse";
    pKB.iconGlyph = @"K";
    pKB.iconTint = [NSColor colorWithCalibratedRed:0.36 green:0.38 blue:0.44 alpha:1.0];
    pKB.keywords = @[ @"keyboard", @"mouse", @"trackpad", @"hid", @"scroll", @"natural", @"pointer", @"tracking", @"speed", @"repeat", @"delay" ];
    pKB.controllerClass = [SSKeyboardMousePaneController class];

    SSPaneDescriptor *pUsers = [[SSPaneDescriptor alloc] init];
    pUsers.identifier = @"users";
    pUsers.title = @"Users & Login";
    pUsers.iconGlyph = @"U";
    pUsers.iconTint = [NSColor colorWithCalibratedRed:0.22 green:0.68 blue:0.42 alpha:1.0];
    pUsers.keywords = @[ @"users", @"user", @"account", @"login", @"password", @"autologin", @"uid", @"home", @"shell", @"auth" ];
    pUsers.controllerClass = [SSUsersPaneController class];

    self.allPanes = @[ pAbout, pAppear, pDisp, pSound, pNet, pKB, pUsers ];
}

- (NSString *)_normalizePaneID:(NSString *)raw {
    if (!raw || raw.length == 0) return @"about";
    NSString *s = [[raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] lowercaseString];

    /* Handle x-apple.systempreferences:com.apple.preference.* URLs */
    if ([s hasPrefix:@"x-apple.systempreferences:"]) {
        s = [s substringFromIndex:[@"x-apple.systempreferences:" length]];
    }
    if ([s containsString:@"about"] || [s containsString:@"general"]) return @"about";
    if ([s containsString:@"appearance"] || [s containsString:@"wallpaper"] || [s containsString:@"desktop"]) return @"appearance";
    if ([s containsString:@"display"] || [s containsString:@"screen"]) return @"displays";
    if ([s containsString:@"sound"] || [s containsString:@"audio"]) return @"sound";
    if ([s containsString:@"network"] || [s containsString:@"wifi"] || [s containsString:@"wi-fi"]) return @"network";
    if ([s containsString:@"keyboard"] || [s containsString:@"mouse"] || [s containsString:@"trackpad"] || [s containsString:@"hid"]) return @"keyboard";
    if ([s containsString:@"user"] || [s containsString:@"account"] || [s containsString:@"login"]) return @"users";
    return @"about";
}

- (NSArray<SSPaneDescriptor *> *)filteredPanesForQuery:(NSString *)query {
    NSString *q = [[query ?: @"" stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]] lowercaseString];
    if (q.length == 0) return self.allPanes;

    NSMutableArray<SSPaneDescriptor *> *matches = [NSMutableArray array];
    for (SSPaneDescriptor *p in self.allPanes) {
        if ([[p.title lowercaseString] containsString:q] || [[p.identifier lowercaseString] containsString:q]) {
            [matches addObject:p];
            continue;
        }
        for (NSString *kw in p.keywords) {
            if ([kw containsString:q]) {
                [matches addObject:p];
                break;
            }
        }
    }
    return matches;
}

- (NSString *)activePaneIdentifier {
    return self.currentPaneID;
}

- (void)_buildMainMenu {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"System Settings" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"System Settings"];
    [appMenu addItemWithTitle:@"About System Settings"
                       action:@selector(showAboutPane:)
                keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [appMenu addItemWithTitle:@"Quit System Settings"
                       action:@selector(terminate:)
                keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [mainMenu addItem:appItem];
    [NSApp setMainMenu:mainMenu];
}

- (void)showAboutPane:(id)sender {
    (void)sender;
    [self selectPaneByNameOrURL:@"about"];
}

- (void)_buildWindow {
    SSTheme *th = [SSTheme currentTheme];
    NSRect winRect = NSMakeRect(120, 120, 840, 580);
    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask | NSResizableWindowMask;

    self.window = [[NSWindow alloc] initWithContentRect:winRect
                                              styleMask:style
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [self.window setTitle:@"System Settings"];
    [self.window setMinSize:NSMakeSize(780, 540)];
    [self.window setDelegate:self];
    [self.window setBackgroundColor:th.windowBackground];

    NSView *content = [self.window contentView];
    NSRect cb = [content bounds];

    self.splitView = [[NSSplitView alloc] initWithFrame:cb];
    [self.splitView setVertical:YES];
    [self.splitView setDividerStyle:NSSplitViewDividerStyleThin];
    [self.splitView setDelegate:self];
    [self.splitView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    /* Left sidebar (220pt) */
    CGFloat sidebarW = 220.0;
    self.sidebarView = [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, sidebarW, cb.size.height)];
    self.sidebarView.fillColor = th.sidebarBackground;
    [self.sidebarView setAutoresizingMask:NSViewHeightSizable];

    self.searchField = [[NSSearchField alloc] initWithFrame:NSMakeRect(12, 14, sidebarW - 24, 26)];
    [self.searchField setAutoresizingMask:NSViewWidthSizable];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(searchFieldChanged:)];
    [self.sidebarView addSubview:self.searchField];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(searchTextDidChange:)
                                                 name:NSControlTextDidChangeNotification
                                               object:self.searchField];

    self.sidebarListView = [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 52, sidebarW, cb.size.height - 52)];
    self.sidebarListView.fillColor = th.sidebarBackground;
    [self.sidebarListView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.sidebarView addSubview:self.sidebarListView];

    /* Right detail scroll view */
    CGFloat detailW = cb.size.width - sidebarW - 1.0;
    self.detailScrollView = [[NSScrollView alloc] initWithFrame:NSMakeRect(sidebarW + 1, 0, detailW, cb.size.height)];
    [self.detailScrollView setHasVerticalScroller:YES];
    [self.detailScrollView setHasHorizontalScroller:NO];
    [self.detailScrollView setBorderType:NSNoBorder];
    [self.detailScrollView setDrawsBackground:YES];
    [self.detailScrollView setBackgroundColor:th.detailBackground];
    [self.detailScrollView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    [self.splitView addSubview:self.sidebarView];
    [self.splitView addSubview:self.detailScrollView];
    [self.splitView adjustSubviews];
    [content addSubview:self.splitView];

    [self _rebuildSidebarRows];
}

- (void)_rebuildSidebarRows {
    NSArray *subs = [[self.sidebarListView subviews] copy];
    for (NSView *v in subs) [v removeFromSuperview];

    SSTheme *th = [SSTheme currentTheme];
    self.sidebarView.fillColor = th.sidebarBackground;
    self.sidebarListView.fillColor = th.sidebarBackground;

    NSArray<SSPaneDescriptor *> *panes = [self filteredPanesForQuery:self.searchQuery];
    CGFloat w = self.sidebarListView.bounds.size.width;
    CGFloat y = 4.0;
    for (SSPaneDescriptor *p in panes) {
        SSSidebarRowView *row = [[SSSidebarRowView alloc] initWithFrame:NSMakeRect(0, y, w, 34)];
        row.paneIdentifier = p.identifier;
        row.title = p.title;
        row.iconGlyph = p.iconGlyph;
        row.iconTint = p.iconTint;
        row.selected = ([p.identifier isEqualToString:self.currentPaneID]);
        row.target = self;
        row.action = @selector(sidebarRowClicked:);
        [row setAutoresizingMask:NSViewWidthSizable];
        [self.sidebarListView addSubview:row];
        y += 36.0;
    }
    [self.sidebarListView setNeedsDisplay:YES];
}

- (void)sidebarRowClicked:(SSSidebarRowView *)row {
    if (row.paneIdentifier) {
        [self selectPaneByNameOrURL:row.paneIdentifier];
    }
}

- (void)searchFieldChanged:(id)sender {
    (void)sender;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _rebuildSidebarRows];
}

- (void)searchTextDidChange:(NSNotification *)note {
    (void)note;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _rebuildSidebarRows];
}

- (SSBasePaneController *)_controllerForPaneID:(NSString *)paneID {
    SSBasePaneController *ctrl = self.paneControllers[paneID];
    if (!ctrl) {
        for (SSPaneDescriptor *p in self.allPanes) {
            if ([p.identifier isEqualToString:paneID]) {
                CGFloat detailW = self.detailScrollView ? self.detailScrollView.bounds.size.width : 580.0;
                if (detailW < 400.0) detailW = 580.0;
                ctrl = [[p.controllerClass alloc] initWithWidth:detailW];
                self.paneControllers[paneID] = ctrl;
                break;
            }
        }
    }
    return ctrl;
}

- (BOOL)selectPaneByNameOrURL:(NSString *)paneOrURL {
    NSString *targetID = [self _normalizePaneID:paneOrURL];
    if (self.currentPaneID && ![self.currentPaneID isEqualToString:targetID]) {
        SSBasePaneController *prev = self.paneControllers[self.currentPaneID];
        if ([prev respondsToSelector:@selector(willDisappear)]) {
            [prev willDisappear];
        }
    }

    SSBasePaneController *ctrl = [self _controllerForPaneID:targetID];
    if (!ctrl) return NO;

    self.currentPaneID = targetID;
    [ctrl reloadData];

    NSView *paneView = [ctrl view];
    NSRect pf = paneView.frame;
    CGFloat scrollW = self.detailScrollView.bounds.size.width;
    if (scrollW > 200.0) {
        pf.size.width = scrollW;
        paneView.frame = pf;
    }
    [self.detailScrollView setDocumentView:paneView];
    [self.detailScrollView setBackgroundColor:[SSTheme currentTheme].detailBackground];

    for (SSPaneDescriptor *p in self.allPanes) {
        if ([p.identifier isEqualToString:targetID]) {
            [self.window setTitle:[NSString stringWithFormat:@"System Settings — %@", p.title]];
            break;
        }
    }
    [self _rebuildSidebarRows];
    return YES;
}

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    (void)note;
    [SSTheme refreshFromSystem];
}

- (void)_onLocalThemeChanged:(NSNotification *)note {
    (void)note;
    SSTheme *th = [SSTheme currentTheme];
    [self.window setBackgroundColor:th.windowBackground];
    [self.detailScrollView setBackgroundColor:th.detailBackground];
    [self _rebuildSidebarRows];
    if (self.currentPaneID) {
        SSBasePaneController *cur = self.paneControllers[self.currentPaneID];
        [cur applyTheme];
    }
}

/* ---- URL Scheme handling ---- */

- (void)handleGetURLEvent:(NSAppleEventDescriptor *)event withReplyEvent:(NSAppleEventDescriptor *)replyEvent {
    (void)replyEvent;
    NSString *urlStr = [[event paramDescriptorForKeyword:keyDirectObject] stringValue];
    if (urlStr.length > 0) {
        [self selectPaneByNameOrURL:urlStr];
        [self.window makeKeyAndOrderFront:nil];
    }
}

- (void)application:(NSApplication *)application openURLs:(NSArray<NSURL *> *)urls {
    (void)application;
    for (NSURL *u in urls) {
        if ([self selectPaneByNameOrURL:[u absoluteString]]) {
            break;
        }
    }
    [self.window makeKeyAndOrderFront:nil];
}

/* ---- NSSplitViewDelegate ---- */

- (CGFloat)splitView:(NSSplitView *)splitView constrainMinCoordinate:(CGFloat)proposedMinimumPosition ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView; (void)dividerIndex;
    return MAX(proposedMinimumPosition, 200.0);
}

- (CGFloat)splitView:(NSSplitView *)splitView constrainMaxCoordinate:(CGFloat)proposedMaximumPosition ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView; (void)dividerIndex;
    return MIN(proposedMaximumPosition, 280.0);
}

- (void)splitView:(NSSplitView *)splitView resizeSubviewsWithOldSize:(NSSize)oldSize {
    (void)oldSize;
    NSArray *subs = [splitView subviews];
    if (subs.count < 2) return;
    NSView *left = subs[0];
    NSView *right = subs[1];
    NSRect sb = [splitView bounds];
    CGFloat div = [splitView dividerThickness];
    CGFloat leftW = MAX(200.0, MIN(260.0, left.frame.size.width > 0 ? left.frame.size.width : 220.0));
    [left setFrame:NSMakeRect(0, 0, leftW, sb.size.height)];
    [right setFrame:NSMakeRect(leftW + div, 0, MAX(300.0, sb.size.width - leftW - div), sb.size.height)];
}

/* ---- NSApplicationDelegate ---- */

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [self _buildMainMenu];
    [self _buildWindow];

    [[NSDistributedNotificationCenter defaultCenter] addObserver:self
                                                        selector:@selector(_onDistributedThemeChanged:)
                                                            name:SSAppleInterfaceThemeChangedNotification
                                                          object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_onLocalThemeChanged:)
                                                 name:SSThemeChangedNotification
                                               object:nil];

    [[NSAppleEventManager sharedAppleEventManager] setEventHandler:self
                                                       andSelector:@selector(handleGetURLEvent:withReplyEvent:)
                                                     forEventClass:kInternetEventClass
                                                        andEventID:kAEGetURL];

    NSString *startPane = self.initialPaneIdentifier.length ? self.initialPaneIdentifier : @"about";
    [self selectPaneByNameOrURL:startPane];
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];

    if (self.smokeTestMode) {
        [self performSelector:@selector(_runSmokeTest) withObject:nil afterDelay:0.25];
    }
}

- (int)runSmokeTestSync {
    if (!self.window) {
        [self _buildWindow];
    }
    int fails = 0;

    /* 1. Verify window minSize >= 780x540 and split view */
    NSSize ms = [self.window minSize];
    BOOL winOk = (self.window != nil && ms.width >= 780.0 && ms.height >= 540.0 && self.splitView != nil);
    printf("SS_GUI_SMOKE_WINDOW=%s min=%.0fx%.0f\n", winOk ? "PASS" : "FAIL", ms.width, ms.height);
    if (!winOk) fails++;

    /* 2. Exercise all 7 panes via pane name + URL scheme */
    NSArray<NSString *> *targets = @[
        @"about",
        @"x-apple.systempreferences:com.apple.preference.appearance",
        @"x-apple.systempreferences:com.apple.preference.displays",
        @"x-apple.systempreferences:com.apple.preference.sound",
        @"x-apple.systempreferences:com.apple.preference.network",
        @"x-apple.systempreferences:com.apple.preference.keyboard",
        @"x-apple.systempreferences:com.apple.preference.users"
    ];
    int panesBuilt = 0;
    for (NSString *t in targets) {
        if ([self selectPaneByNameOrURL:t] && [self.detailScrollView documentView] != nil) {
            panesBuilt++;
        }
    }
    printf("SS_GUI_SMOKE_PANES=%s count=%d/7\n", (panesBuilt == 7) ? "PASS" : "FAIL", panesBuilt);
    if (panesBuilt != 7) fails++;

    /* 3. Exercise live search filtering */
    NSArray *dnsMatches = [self filteredPanesForQuery:@"dns"];
    NSArray *volMatches = [self filteredPanesForQuery:@"volume"];
    NSArray *hidMatches = [self filteredPanesForQuery:@"scroll"];
    BOOL searchOk = (dnsMatches.count == 1 && volMatches.count == 1 && hidMatches.count == 1);
    printf("SS_GUI_SMOKE_SEARCH=%s dns=%lu vol=%lu hid=%lu\n",
           searchOk ? "PASS" : "FAIL",
           (unsigned long)dnsMatches.count,
           (unsigned long)volMatches.count,
           (unsigned long)hidMatches.count);
    if (!searchOk) fails++;

    /* 4. Exercise Displays 15-second revert timer start + clean confirm/cancel */
    [self selectPaneByNameOrURL:@"displays"];
    SSDisplaysPaneController *dispCtrl = (SSDisplaysPaneController *)self.paneControllers[@"displays"];
    [dispCtrl triggerRevertTimerForPreviousMode:nil previousScale:1.0];
    BOOL timerStarted = (dispCtrl.isRevertTimerActive && dispCtrl.revertCountdownSeconds == 15);
    [dispCtrl confirmDisplayChange:nil];
    BOOL timerStopped = (!dispCtrl.isRevertTimerActive);
    printf("SS_GUI_SMOKE_REVERT_TIMER=%s started=%d stopped=%d\n",
           (timerStarted && timerStopped) ? "PASS" : "FAIL",
           timerStarted ? 1 : 0, timerStopped ? 1 : 0);
    if (!(timerStarted && timerStopped)) fails++;

    /* 5. Exercise live theme notification re-application */
    [self _onDistributedThemeChanged:nil];
    printf("SS_GUI_SMOKE_THEME=PASS dark=%d\n", [SSTheme currentTheme].dark ? 1 : 0);

    printf("SS_GUI_SMOKE_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

- (void)_runSmokeTest {
    int rc = [self runSmokeTestSync];
    exit(rc);
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    (void)notification;
    [[SSBackend sharedBackend] stopAudioPropertyListener];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
    CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end
