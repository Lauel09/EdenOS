/* SPDX-License-Identifier: MPL-2.0 */
#import "SSAppController.h"
#import "SSPaneViews.h"
#import "SSBackend.h"
#import "SSTheme.h"
#import <CoreFoundation/CoreFoundation.h>
#import <notify.h>
#import <stdatomic.h>

static NSString *const SSSelectPaneNotification = @"com.edenos.SystemSettings.SelectPane";

@interface NSApplication (SSWakeSupport)
- (void)_wakeUp;
@end

@interface SSPrivacyPaneController (SSSmokeSupport)
- (NSSwitch *)aiSwitch;
- (NSString *)privacyPostureText;
@end

@implementation SSPaneDescriptor
@end

/* ---- Custom 1px Hairline SplitView (transparent over NSVisualEffectView) ---- */

@interface SSSplitView : NSSplitView
@end

@implementation SSSplitView

- (BOOL)isOpaque {
    return NO;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (CGFloat)dividerThickness {
    return 1.0;
}

- (void)drawDividerInRect:(NSRect)rect {
    [[NSColor separatorColor] setFill];
    NSRectFillUsingOperation(rect, NSCompositingOperationSourceOver);
}

@end

/* ---- Sidebar User Profile Header (NON-FLIPPED for crisp avatar & typography) ---- */

@interface SSSidebarProfileView : NSView
@property (nonatomic, copy) NSString *fullName;
@property (nonatomic, copy) NSString *subtitle;
@property (nonatomic, copy) NSString *initials;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation SSSidebarProfileView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    /* Circular gradient avatar (36x36pt) */
    CGFloat avSize = 36.0;
    NSRect avRect = NSMakeRect(16.0, floor((b.size.height - avSize) * 0.5), avSize, avSize);
    NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:avRect];

    NSColor *topCol = [NSColor controlAccentColor];
    NSColor *botCol = [NSColor systemIndigoColor];
    NSGradient *grad = [[NSGradient alloc] initWithStartingColor:topCol endingColor:botCol];
    [grad drawInBezierPath:circle angle:-90.0];

    /* Subtle rim around avatar */
    [[[NSColor whiteColor] colorWithAlphaComponent:0.25] setStroke];
    [circle setLineWidth:0.75];
    [circle stroke];

    /* Crisp white initials */
    NSString *initTxt = self.initials.length ? self.initials : @"U";
    NSDictionary *initAttrs = @{
        NSFontAttributeName : [NSFont boldSystemFontOfSize:14.0],
        NSForegroundColorAttributeName : [NSColor whiteColor]
    };
    NSSize isz = [initTxt sizeWithAttributes:initAttrs];
    [initTxt drawAtPoint:NSMakePoint(floor(NSMidX(avRect) - isz.width * 0.5),
                                     floor(NSMidY(avRect) - isz.height * 0.5))
          withAttributes:initAttrs];

    /* Name + "Local Account" subtitle */
    CGFloat tx = NSMaxX(avRect) + 11.0;
    CGFloat maxW = MAX(40.0, b.size.width - tx - 12.0);
    NSString *name = self.fullName.length ? self.fullName : @"Eden User";
    NSString *sub = self.subtitle.length ? self.subtitle : @"Local Account";

    NSDictionary *nameAttrs = @{
        NSFontAttributeName : [NSFont boldSystemFontOfSize:13.0],
        NSForegroundColorAttributeName : [NSColor labelColor]
    };
    NSDictionary *subAttrs = @{
        NSFontAttributeName : [NSFont systemFontOfSize:11.0],
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor]
    };
    [name drawInRect:NSMakeRect(tx, floor(b.size.height * 0.5) + 1.0, maxW, 18.0)
        withAttributes:nameAttrs];
    [sub drawInRect:NSMakeRect(tx, floor(b.size.height * 0.5) - 16.0, maxW, 16.0)
        withAttributes:subAttrs];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    id target = self.target;
    SEL action = self.action;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

@end

/* ---- Modern macOS Sidebar Row (NON-FLIPPED for upright vector NSImage symbols) ---- */

@interface SSSidebarRowView : NSView
@property (nonatomic, copy) NSString *paneIdentifier;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *symbolName;
@property (nonatomic, copy) NSString *iconGlyph;
@property (nonatomic, strong) NSColor *iconTint;
@property (nonatomic, assign) BOOL selected;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
@end

@implementation SSSidebarRowView

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];

    if (self.selected) {
        NSRect pill = NSInsetRect(b, 10.0, 1.0);
        NSBezierPath *bg = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:8.0 yRadius:8.0];
        [[NSColor controlAccentColor] setFill];
        [bg fill];
    }

    /* macOS rounded-square (20x20pt, 5pt radius) colored icon badge */
    CGFloat badgeSize = 20.0;
    NSRect badgeRect =
        NSMakeRect(18.0, floor((b.size.height - badgeSize) * 0.5), badgeSize, badgeSize);
    NSBezierPath *badgePath = [NSBezierPath bezierPathWithRoundedRect:badgeRect
                                                              xRadius:5.0
                                                              yRadius:5.0];
    [(self.iconTint ?: [NSColor controlAccentColor]) setFill];
    [badgePath fill];

    if (self.selected) {
        /* Subtle translucent white rim keeps blue badges crisp on the blue selection pill */
        [[[NSColor whiteColor] colorWithAlphaComponent:0.40] setStroke];
        [badgePath setLineWidth:0.75];
        [badgePath stroke];
    }

    /* Crisp white vector system symbol from CoreGlyphs.bundle */
    NSImage *sym = SSSystemSymbolImage(self.symbolName, 12.0, [NSColor whiteColor]);
    if (sym) {
        CGFloat symSize = 12.0;
        NSRect symRect = NSMakeRect(floor(NSMidX(badgeRect) - symSize * 0.5),
                                    floor(NSMidY(badgeRect) - symSize * 0.5), symSize, symSize);
        [sym drawInRect:symRect
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0];
    }

    /* Sidebar row title */
    NSFont *titleFont = self.selected ? [NSFont systemFontOfSize:13.0 weight:NSFontWeightMedium]
                                      : [NSFont systemFontOfSize:13.0];
    NSColor *titleColor = self.selected ? [NSColor whiteColor] : [NSColor labelColor];
    NSDictionary *titleAttrs =
        @{NSFontAttributeName : titleFont, NSForegroundColorAttributeName : titleColor};
    NSString *t = self.title ?: @"";
    NSSize tsz = [t sizeWithAttributes:titleAttrs];
    CGFloat ty = floor((b.size.height - tsz.height) * 0.5);
    [t drawAtPoint:NSMakePoint(47.0, ty) withAttributes:titleAttrs];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    id target = self.target;
    SEL action = self.action;
    if (target && action) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [target performSelector:action withObject:self];
#pragma clang diagnostic pop
    }
}

- (void)mouseUp:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseDown:(NSEvent *)event {
    (void)event;
}

- (void)rightMouseUp:(NSEvent *)event {
    (void)event;
}

@end

/* ---- Main Window Subclass (suppresses redundant AppKit echo displayIfNeeded) ---- */

@interface SSMainWindow : NSWindow
@property (nonatomic, assign) CFTimeInterval suppressRedundantDisplayUntil;
@end

@implementation SSMainWindow

- (void)displayIfNeeded {
    if (self.suppressRedundantDisplayUntil > 0.0 &&
        CFAbsoluteTimeGetCurrent() < self.suppressRedundantDisplayUntil) {
        [self setViewsNeedDisplay:NO];
        return;
    }
    [super displayIfNeeded];
}

@end

/* ---- SSAppController ---- */

@interface SSAppController () {
    int _harmonyNotifyToken;
    atomic_bool _distributedThemeRefreshPending;
    atomic_bool _localThemeApplyPending;
    BOOL _applyingLocalTheme;
    BOOL _localThemeReapplyNeeded;
    NSUInteger _presentFlushCount;
    NSUInteger _themeApplyCount;
}
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) SSSplitView *splitView;
@property (nonatomic, strong) NSVisualEffectView *sidebarEffectView;
@property (nonatomic, strong) SSFlippedView *sidebarContentView;
@property (nonatomic, strong) NSSearchField *searchField;
@property (nonatomic, strong) SSSidebarProfileView *profileView;
@property (nonatomic, strong) SSFlippedView *profileDivider;
@property (nonatomic, strong) SSFlippedView *sidebarListView;
@property (nonatomic, strong) NSScrollView *detailScrollView;

@property (nonatomic, strong) NSArray<SSPaneDescriptor *> *allPanes;
@property (nonatomic, strong)
    NSMutableDictionary<NSString *, SSBasePaneController *> *paneControllers;
@property (nonatomic, copy) NSString *currentPaneID;
@property (nonatomic, copy) NSString *searchQuery;
@end

@implementation SSAppController

- (instancetype)init {
    self = [super init];
    if (self) {
        _harmonyNotifyToken = -1;
        atomic_init(&_distributedThemeRefreshPending, false);
        atomic_init(&_localThemeApplyPending, false);
        _applyingLocalTheme = NO;
        _localThemeReapplyNeeded = NO;
        _presentFlushCount = 0;
        _themeApplyCount = 0;
        _paneControllers = [NSMutableDictionary dictionary];
        _searchQuery = @"";
        [self _buildPaneCatalog];
    }
    return self;
}

- (void)dealloc {
    if (_harmonyNotifyToken != -1) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
}

- (void)_buildPaneCatalog {
    SSPaneDescriptor *pAbout = [[SSPaneDescriptor alloc] init];
    pAbout.identifier = @"about";
    pAbout.title = @"General";
    pAbout.symbolName = @"gearshape.fill";
    pAbout.iconGlyph = @"i";
    pAbout.iconTint = [NSColor systemGrayColor];
    pAbout.keywords = @[
        @"general", @"about", @"hardware", @"cpu", @"memory", @"ram", @"storage", @"disk",
        @"kernel", @"version", @"architecture", @"model"
    ];
    pAbout.controllerClass = [SSAboutPaneController class];

    SSPaneDescriptor *pAppear = [[SSPaneDescriptor alloc] init];
    pAppear.identifier = @"appearance";
    pAppear.title = @"Appearance";
    pAppear.symbolName = @"paintbrush";
    pAppear.iconGlyph = @"A";
    pAppear.iconTint = [NSColor systemIndigoColor];
    pAppear.keywords = @[
        @"appearance", @"wallpaper", @"desktop", @"picture", @"theme", @"dark", @"light", @"mode",
        @"background"
    ];
    pAppear.controllerClass = [SSAppearancePaneController class];

    SSPaneDescriptor *pDisp = [[SSPaneDescriptor alloc] init];
    pDisp.identifier = @"displays";
    pDisp.title = @"Displays";
    pDisp.symbolName = @"display";
    pDisp.iconGlyph = @"D";
    pDisp.iconTint = [NSColor systemBlueColor];
    pDisp.keywords = @[
        @"display", @"displays", @"screen", @"monitor", @"resolution", @"hidpi", @"retina",
        @"scale", @"refresh"
    ];
    pDisp.controllerClass = [SSDisplaysPaneController class];

    SSPaneDescriptor *pSound = [[SSPaneDescriptor alloc] init];
    pSound.identifier = @"sound";
    pSound.title = @"Sound";
    pSound.symbolName = @"speaker.wave.2.fill";
    pSound.iconGlyph = @"S";
    pSound.iconTint = [NSColor systemPinkColor];
    pSound.keywords = @[
        @"sound", @"audio", @"volume", @"mute", @"speaker", @"output", @"coreaudio", @"alert",
        @"chime", @"decibel"
    ];
    pSound.controllerClass = [SSSoundPaneController class];

    SSPaneDescriptor *pNet = [[SSPaneDescriptor alloc] init];
    pNet.identifier = @"network";
    pNet.title = @"Network & Wi-Fi";
    pNet.symbolName = @"wifi";
    pNet.iconGlyph = @"W";
    pNet.iconTint = [NSColor systemBlueColor];
    pNet.keywords = @[
        @"network", @"wifi", @"wi-fi", @"wireless", @"ethernet", @"en0", @"ip", @"ipv4", @"dns",
        @"router", @"resolv", @"ssid"
    ];
    pNet.controllerClass = [SSNetworkPaneController class];

    SSPaneDescriptor *pKB = [[SSPaneDescriptor alloc] init];
    pKB.identifier = @"keyboard";
    pKB.title = @"Keyboard & Mouse";
    pKB.symbolName = @"keyboard";
    pKB.iconGlyph = @"K";
    pKB.iconTint = [NSColor systemGrayColor];
    pKB.keywords = @[
        @"keyboard", @"mouse", @"trackpad", @"hid", @"scroll", @"natural", @"pointer", @"tracking",
        @"speed", @"repeat", @"delay"
    ];
    pKB.controllerClass = [SSKeyboardMousePaneController class];

    SSPaneDescriptor *pUsers = [[SSPaneDescriptor alloc] init];
    pUsers.identifier = @"users";
    pUsers.title = @"Users & Login";
    pUsers.symbolName = @"person.2";
    pUsers.iconGlyph = @"U";
    pUsers.iconTint = [NSColor systemGreenColor];
    pUsers.keywords = @[
        @"users", @"user", @"account", @"login", @"password", @"autologin", @"uid", @"home",
        @"shell", @"auth"
    ];
    pUsers.controllerClass = [SSUsersPaneController class];

    SSPaneDescriptor *pPrivacy = [[SSPaneDescriptor alloc] init];
    pPrivacy.identifier = @"privacy";
    pPrivacy.title = @"Privacy & Security";
    pPrivacy.symbolName = @"lock.fill";
    pPrivacy.iconGlyph = @"P";
    pPrivacy.iconTint = [NSColor systemBlueColor];
    pPrivacy.keywords = @[
        @"privacy", @"security", @"ai", @"foundationmodels", @"on-device", @"location",
        @"diagnostics", @"telemetry", @"cloud", @"sync", @"opt-in"
    ];
    pPrivacy.controllerClass = [SSPrivacyPaneController class];

    self.allPanes = @[ pAbout, pAppear, pDisp, pSound, pNet, pKB, pUsers, pPrivacy ];
}

- (NSString *)_normalizePaneID:(NSString *)raw {
    if (!raw || raw.length == 0)
        return @"about";
    NSString *s =
        [[raw stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]
            lowercaseString];

    /* Handle x-apple.systempreferences:com.apple.preference.* URLs */
    if ([s hasPrefix:@"x-apple.systempreferences:"]) {
        s = [s substringFromIndex:[@"x-apple.systempreferences:" length]];
    }
    if ([s containsString:@"about"] || [s containsString:@"general"])
        return @"about";
    if ([s containsString:@"appearance"] || [s containsString:@"wallpaper"] ||
        [s containsString:@"desktop"])
        return @"appearance";
    if ([s containsString:@"display"] || [s containsString:@"screen"])
        return @"displays";
    if ([s containsString:@"sound"] || [s containsString:@"audio"])
        return @"sound";
    if ([s containsString:@"network"] || [s containsString:@"wifi"] || [s containsString:@"wi-fi"])
        return @"network";
    if ([s containsString:@"keyboard"] || [s containsString:@"mouse"] ||
        [s containsString:@"trackpad"] || [s containsString:@"hid"])
        return @"keyboard";
    if ([s containsString:@"user"] || [s containsString:@"account"] || [s containsString:@"login"])
        return @"users";
    if ([s containsString:@"privacy"] || [s containsString:@"security"] ||
        [s containsString:@"telemetry"] || [s containsString:@"location"] ||
        [s containsString:@"cloud"])
        return @"privacy";
    return @"about";
}

- (NSArray<SSPaneDescriptor *> *)filteredPanesForQuery:(NSString *)query {
    NSString *q = [[query ?: @""
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]
        lowercaseString];
    if (q.length == 0)
        return self.allPanes;

    NSMutableArray<SSPaneDescriptor *> *matches = [NSMutableArray array];
    for (SSPaneDescriptor *p in self.allPanes) {
        if ([[p.title lowercaseString] containsString:q] ||
            [[p.identifier lowercaseString] containsString:q]) {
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
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"System Settings"
                                                     action:NULL
                                              keyEquivalent:@""];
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

- (void)profileHeaderClicked:(id)sender {
    (void)sender;
    [self selectPaneByNameOrURL:@"users"];
}

- (void)_buildWindow {
    SSTheme *th = [SSTheme currentTheme];
    NSRect winRect = NSMakeRect(120, 100, 860, 600);
    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask |
                       NSResizableWindowMask;

    self.window = [[SSMainWindow alloc] initWithContentRect:winRect
                                                  styleMask:style
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
    [self.window setTitle:@"System Settings"];
    [self.window setMinSize:NSMakeSize(780, 540)];
    [self.window setDelegate:self];
    [SSTheme applyAppearanceToWindow:self.window];
    [self.window setBackgroundColor:th.windowBackground];

    NSView *content = [self.window contentView];
    NSRect cb = [content bounds];

    self.splitView = [[SSSplitView alloc] initWithFrame:cb];
    [self.splitView setVertical:YES];
    [self.splitView setDividerStyle:NSSplitViewDividerStyleThin];
    [self.splitView setDelegate:self];
    [self.splitView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    /* Left frosted sidebar (236pt) powered by real NSVisualEffectView */
    CGFloat sidebarW = 236.0;
    self.sidebarEffectView =
        [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, sidebarW, cb.size.height)];
    [self.sidebarEffectView setMaterial:NSVisualEffectMaterialSidebar];
    [self.sidebarEffectView setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
    [self.sidebarEffectView setState:NSVisualEffectStateFollowsWindowActiveState];
    [self.sidebarEffectView setAutoresizingMask:NSViewHeightSizable];

    /* Flipped container inside sidebarEffectView for top-down layout */
    self.sidebarContentView =
        [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, sidebarW, cb.size.height)];
    self.sidebarContentView.fillColor = th.sidebarBackground;
    [self.sidebarContentView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.sidebarEffectView addSubview:self.sidebarContentView];

    /* Search field pill */
    self.searchField = [[NSSearchField alloc] initWithFrame:NSMakeRect(14, 14, sidebarW - 28, 26)];
    [[self.searchField cell] setPlaceholderString:@"Search"];
    [self.searchField setAutoresizingMask:NSViewWidthSizable];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(searchFieldChanged:)];
    [self.sidebarContentView addSubview:self.searchField];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(searchTextDidChange:)
                                                 name:NSControlTextDidChangeNotification
                                               object:self.searchField];

    /* User profile header */
    SSUserInfo *userInfo = [[SSBackend sharedBackend] currentUserInfo];
    self.profileView = [[SSSidebarProfileView alloc] initWithFrame:NSMakeRect(0, 48, sidebarW, 52)];
    self.profileView.fullName = userInfo.fullName.length ? userInfo.fullName : userInfo.username;
    self.profileView.subtitle = @"Local Account";
    self.profileView.initials = userInfo.initials;
    self.profileView.target = self;
    self.profileView.action = @selector(profileHeaderClicked:);
    [self.profileView setAutoresizingMask:NSViewWidthSizable];
    [self.sidebarContentView addSubview:self.profileView];

    /* Subtle hairline divider under profile header */
    self.profileDivider =
        [[SSFlippedView alloc] initWithFrame:NSMakeRect(14, 106, sidebarW - 28, 1)];
    self.profileDivider.fillColor = [NSColor separatorColor];
    [self.profileDivider setAutoresizingMask:NSViewWidthSizable];
    [self.sidebarContentView addSubview:self.profileDivider];

    /* Transparent sidebar list container */
    self.sidebarListView =
        [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 114, sidebarW, cb.size.height - 114)];
    self.sidebarListView.fillColor = nil;
    [self.sidebarListView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.sidebarContentView addSubview:self.sidebarListView];

    /* Right detail scroll view */
    CGFloat detailW = cb.size.width - sidebarW - 1.0;
    self.detailScrollView =
        [[NSScrollView alloc] initWithFrame:NSMakeRect(sidebarW + 1, 0, detailW, cb.size.height)];
    [self.detailScrollView setHasVerticalScroller:YES];
    [self.detailScrollView setHasHorizontalScroller:NO];
    [self.detailScrollView setAutohidesScrollers:YES];
    [self.detailScrollView setBorderType:NSNoBorder];
    [self.detailScrollView setDrawsBackground:YES];
    [self.detailScrollView setBackgroundColor:th.detailBackground];
    [self.detailScrollView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];

    [self.splitView addSubview:self.sidebarEffectView];
    [self.splitView addSubview:self.detailScrollView];
    [self.splitView adjustSubviews];
    [self splitView:self.splitView resizeSubviewsWithOldSize:cb.size];
    [content addSubview:self.splitView];

    [self _rebuildSidebarRows];
}

- (void)_rebuildSidebarRows {
    SSTheme *th = [SSTheme currentTheme];
    self.sidebarContentView.fillColor = th.sidebarBackground;
    self.sidebarListView.fillColor = nil;
    self.profileDivider.fillColor = [NSColor separatorColor];

    NSArray<SSPaneDescriptor *> *panes = [self filteredPanesForQuery:self.searchQuery];
    NSArray<NSView *> *existing = [self.sidebarListView subviews];
    BOOL canReuse = (existing.count == panes.count);
    if (canReuse) {
        for (NSUInteger i = 0; i < panes.count; i++) {
            NSView *v = existing[i];
            if (![v isKindOfClass:[SSSidebarRowView class]] ||
                ![((SSSidebarRowView *)v).paneIdentifier isEqualToString:panes[i].identifier]) {
                canReuse = NO;
                break;
            }
        }
    }

    if (canReuse) {
        for (NSUInteger i = 0; i < panes.count; i++) {
            SSSidebarRowView *row = (SSSidebarRowView *)existing[i];
            row.selected = ([panes[i].identifier isEqualToString:self.currentPaneID]);
            [row setNeedsDisplay:YES];
        }
    } else {
        NSArray *subs = [existing copy];
        for (NSView *v in subs)
            [v removeFromSuperview];

        CGFloat w = self.sidebarListView.bounds.size.width;
        CGFloat y = 2.0;
        for (SSPaneDescriptor *p in panes) {
            SSSidebarRowView *row =
                [[SSSidebarRowView alloc] initWithFrame:NSMakeRect(0, y, w, 32)];
            row.paneIdentifier = p.identifier;
            row.title = p.title;
            row.symbolName = p.symbolName;
            row.iconGlyph = p.iconGlyph;
            row.iconTint = p.iconTint;
            row.selected = ([p.identifier isEqualToString:self.currentPaneID]);
            row.target = self;
            row.action = @selector(sidebarRowClicked:);
            [row setAutoresizingMask:NSViewWidthSizable];
            [self.sidebarListView addSubview:row];
            y += 35.0;
        }
    }
    [self.sidebarListView setNeedsDisplay:YES];
    [self.profileView setNeedsDisplay:YES];
    [self.sidebarEffectView setNeedsDisplay:YES];
}

- (void)sidebarRowClicked:(SSSidebarRowView *)row {
    NSString *paneID = [row.paneIdentifier copy];
    if (paneID.length == 0)
        return;
    [self selectPaneByNameOrURL:paneID];
}

- (void)_wakeMainRunLoop {
    if (NSApp) {
        NSEvent *ev = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                         location:NSZeroPoint
                                    modifierFlags:0
                                        timestamp:0
                                     windowNumber:0
                                          context:nil
                                          subtype:0
                                            data1:0
                                            data2:0];
        if (ev) {
            [NSApp postEvent:ev atStart:NO];
        }
        if ([NSApp respondsToSelector:@selector(_wakeUp)]) {
            [NSApp _wakeUp];
        }
    }
    CFRunLoopWakeUp(CFRunLoopGetMain());
}

- (void)_presentWindowImmediately {
    if (!self.window)
        return;
    if ([self.window isVisible]) {
        [self.window display];
        [self.window setViewsNeedDisplay:NO];
        if ([self.window isKindOfClass:[SSMainWindow class]]) {
            ((SSMainWindow *)self.window).suppressRedundantDisplayUntil =
                CFAbsoluteTimeGetCurrent() + 0.50;
        }
        _presentFlushCount++;
        [self _wakeMainRunLoop];
    }
}

- (void)_presentViewsImmediately:(NSArray<NSView *> *)views {
    if (!self.window)
        return;
    if (![self.window isVisible])
        return;
    [self.window disableFlushWindow];
    for (NSView *v in views) {
        if (v && [v window] == self.window) {
            [v display];
        }
    }
    [self.window enableFlushWindow];
    [self.window flushWindow];
    [self.window setViewsNeedDisplay:NO];
    if ([self.window isKindOfClass:[SSMainWindow class]]) {
        ((SSMainWindow *)self.window).suppressRedundantDisplayUntil =
            CFAbsoluteTimeGetCurrent() + 0.35;
    }
    _presentFlushCount++;
    [self _wakeMainRunLoop];
}

- (void)searchFieldChanged:(id)sender {
    (void)sender;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _rebuildSidebarRows];
    [self _presentWindowImmediately];
}

- (void)searchTextDidChange:(NSNotification *)note {
    (void)note;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _rebuildSidebarRows];
    [self _presentWindowImmediately];
}

- (SSBasePaneController *)_controllerForPaneID:(NSString *)paneID {
    SSBasePaneController *ctrl = self.paneControllers[paneID];
    if (!ctrl) {
        for (SSPaneDescriptor *p in self.allPanes) {
            if ([p.identifier isEqualToString:paneID]) {
                CGFloat detailW =
                    self.detailScrollView ? self.detailScrollView.bounds.size.width : 600.0;
                if (detailW < 400.0)
                    detailW = 600.0;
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
    if (!ctrl)
        return NO;

    self.currentPaneID = targetID;
    [ctrl reloadData];

    NSView *paneView = [ctrl view];
    NSRect pf = paneView.frame;
    CGFloat scrollW = self.detailScrollView.bounds.size.width;
    if (scrollW > 200.0) {
        pf.size.width = scrollW;
        paneView.frame = pf;
    }
    SSTheme *th = [SSTheme currentTheme];
    [self.detailScrollView setDocumentView:paneView];
    [self.detailScrollView setDrawsBackground:YES];
    [self.detailScrollView setBackgroundColor:th.detailBackground];
    NSClipView *clip = [self.detailScrollView contentView];
    if ([clip isKindOfClass:[NSClipView class]]) {
        [clip setDrawsBackground:YES];
        [clip setBackgroundColor:th.detailBackground];
    }

    [self _rebuildSidebarRows];
    [self _presentViewsImmediately:@[ self.sidebarListView, self.detailScrollView ]];
    if (getenv("SS_VF6E_READY_MARKER")) {
        printf("SS_VF6E_PANE_READY=%s\n", [self.currentPaneID UTF8String]);
        fflush(stdout);
    }
    return YES;
}

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    (void)note;
    if ([NSThread isMainThread]) {
        atomic_store(&_distributedThemeRefreshPending, false);
        NSUInteger before = _themeApplyCount;
        [SSTheme refreshFromSystem];
        /* If our own broadcast echoed back and nothing changed, suppress any redundant
           AppKit full-window redraw queued by NSApplication's theme observer. */
        if (_themeApplyCount == before && self.window && !_applyingLocalTheme) {
            [self.window setViewsNeedDisplay:NO];
        }
        return;
    }
    if (atomic_exchange(&_distributedThemeRefreshPending, true)) {
        [self _wakeMainRunLoop];
        return;
    }
    __weak SSAppController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        SSAppController *strongSelf = weakSelf;
        if (!strongSelf)
            return;
        atomic_store(&strongSelf->_distributedThemeRefreshPending, false);
        NSUInteger before = strongSelf->_themeApplyCount;
        [SSTheme refreshFromSystem];
        if (strongSelf->_themeApplyCount == before && strongSelf.window &&
            !strongSelf->_applyingLocalTheme) {
            [strongSelf.window setViewsNeedDisplay:NO];
        }
    });
    [self _wakeMainRunLoop];
}

- (void)_onDistributedSelectPane:(NSNotification *)note {
    NSString *pane = nil;
    if ([note.object isKindOfClass:[NSString class]]) {
        pane = [(NSString *)note.object copy];
    } else if ([note.userInfo[@"pane"] isKindOfClass:[NSString class]]) {
        pane = [(NSString *)note.userInfo[@"pane"] copy];
    }
    if (pane.length > 0) {
        __weak SSAppController *weakSelf = self;
        dispatch_async(dispatch_get_main_queue(), ^{
            [weakSelf selectPaneByNameOrURL:pane];
        });
        [self _wakeMainRunLoop];
    }
}

- (void)_applyLocalThemeChangeNow {
    if (_applyingLocalTheme) {
        _localThemeReapplyNeeded = YES;
        return;
    }
    _applyingLocalTheme = YES;
    NSUInteger pass = 0;
    SSTheme *th = nil;
    do {
        _localThemeReapplyNeeded = NO;
        pass++;
        _themeApplyCount++;
        th = [SSTheme currentTheme];
        [SSTheme applyAppearanceToWindow:self.window];
        [self.window setBackgroundColor:th.windowBackground];
        [self.detailScrollView setDrawsBackground:YES];
        [self.detailScrollView setBackgroundColor:th.detailBackground];
        NSClipView *clip = [self.detailScrollView contentView];
        if ([clip isKindOfClass:[NSClipView class]]) {
            [clip setDrawsBackground:YES];
            [clip setBackgroundColor:th.detailBackground];
        }
        [self _rebuildSidebarRows];
        if (self.currentPaneID) {
            SSBasePaneController *cur = self.paneControllers[self.currentPaneID];
            if (cur) {
                [cur applyTheme];
                NSView *paneView = [cur view];
                if ([self.detailScrollView documentView] != paneView) {
                    [self.detailScrollView setDocumentView:paneView];
                }
            }
        }
        [self _presentWindowImmediately];
    } while (_localThemeReapplyNeeded && pass < 8);
    _applyingLocalTheme = NO;
    if (self.window) {
        [self.window setViewsNeedDisplay:NO];
    }
    if (getenv("SS_VF6E_READY_MARKER")) {
        printf("SS_VF6E_THEME_READY=%d\n", th.dark ? 1 : 0);
        fflush(stdout);
    }
}

- (void)_onLocalThemeChanged:(NSNotification *)note {
    (void)note;
    if ([NSThread isMainThread]) {
        atomic_store(&_localThemeApplyPending, false);
        [self _applyLocalThemeChangeNow];
        return;
    }
    if (atomic_exchange(&_localThemeApplyPending, true)) {
        [self _wakeMainRunLoop];
        return;
    }
    __weak SSAppController *weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        SSAppController *strongSelf = weakSelf;
        if (!strongSelf)
            return;
        atomic_store(&strongSelf->_localThemeApplyPending, false);
        [strongSelf _applyLocalThemeChangeNow];
    });
    [self _wakeMainRunLoop];
}

/* ---- URL Scheme handling ---- */

- (void)handleGetURLEvent:(NSAppleEventDescriptor *)event
           withReplyEvent:(NSAppleEventDescriptor *)replyEvent {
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

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMinCoordinate:(CGFloat)proposedMinimumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    return MAX(proposedMinimumPosition, 210.0);
}

- (CGFloat)splitView:(NSSplitView *)splitView
    constrainMaxCoordinate:(CGFloat)proposedMaximumPosition
               ofSubviewAt:(NSInteger)dividerIndex {
    (void)splitView;
    (void)dividerIndex;
    return MIN(proposedMaximumPosition, 280.0);
}

- (void)splitView:(NSSplitView *)splitView resizeSubviewsWithOldSize:(NSSize)oldSize {
    (void)oldSize;
    NSArray *subs = [splitView subviews];
    if (subs.count < 2)
        return;
    NSView *left = subs[0];
    NSView *right = subs[1];
    NSRect sb = [splitView bounds];
    CGFloat div = [splitView dividerThickness];
    CGFloat leftW =
        MAX(210.0, MIN(270.0, left.frame.size.width > 0 ? left.frame.size.width : 236.0));
    [left setFrame:NSMakeRect(0, 0, leftW, sb.size.height)];
    [right setFrame:NSMakeRect(leftW + div, 0, MAX(300.0, sb.size.width - leftW - div),
                               sb.size.height)];
    if (self.sidebarContentView) {
        [self.sidebarContentView setFrame:NSMakeRect(0, 0, leftW, sb.size.height)];
    }
    if (self.profileDivider) {
        [self.profileDivider setFrame:NSMakeRect(14, 106, MAX(0.0, leftW - 28.0), 1)];
    }
    if (self.sidebarListView) {
        [self.sidebarListView setFrame:NSMakeRect(0, 114, leftW, MAX(0.0, sb.size.height - 114.0))];
    }
}

/* ---- NSApplicationDelegate ---- */

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [SSTheme currentTheme];
    [self _buildMainMenu];
    [self _buildWindow];

    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(_onDistributedThemeChanged:)
               name:SSAppleInterfaceThemeChangedNotification
             object:nil];
    {
        __weak SSAppController *weakSelf = self;
        notify_register_dispatch("org.edenos.harmony.themeChanged", &_harmonyNotifyToken,
                                 dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0), ^(int token) {
                                     (void)token;
                                     [weakSelf _onDistributedThemeChanged:nil];
                                 });
    }
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(_onDistributedSelectPane:)
               name:SSSelectPaneNotification
             object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(_onLocalThemeChanged:)
                                                 name:SSThemeChangedNotification
                                               object:nil];

    [[NSAppleEventManager sharedAppleEventManager]
        setEventHandler:self
            andSelector:@selector(handleGetURLEvent:withReplyEvent:)
          forEventClass:kInternetEventClass
             andEventID:kAEGetURL];

    NSString *startPane = self.initialPaneIdentifier.length ? self.initialPaneIdentifier : @"about";
    [self selectPaneByNameOrURL:startPane];
    [self.window center];
    {
        const char *envX = getenv("SS_WINDOW_X");
        const char *envY = getenv("SS_WINDOW_Y");
        if ((envX && envX[0]) || (envY && envY[0])) {
            NSRect f = [self.window frame];
            if (envX && envX[0])
                f.origin.x = (CGFloat)atof(envX);
            if (envY && envY[0])
                f.origin.y = (CGFloat)atof(envY);
            [self.window setFrameOrigin:f.origin];
        }
    }
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeMainWindow];
    [self _presentWindowImmediately];
    if (getenv("SS_VF6E_READY_MARKER")) {
        printf("SS_VF6E_LAUNCH_READY=%s\n", [self.currentPaneID UTF8String]);
        fflush(stdout);
    }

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
    BOOL winOk =
        (self.window != nil && ms.width >= 780.0 && ms.height >= 540.0 && self.splitView != nil);
    printf("SS_GUI_SMOKE_WINDOW=%s min=%.0fx%.0f\n", winOk ? "PASS" : "FAIL", ms.width, ms.height);
    if (!winOk)
        fails++;

    /* 2. Exercise all 8 panes via pane name + URL scheme */
    NSArray<NSString *> *targets = @[
        @"about", @"x-apple.systempreferences:com.apple.preference.appearance",
        @"x-apple.systempreferences:com.apple.preference.displays",
        @"x-apple.systempreferences:com.apple.preference.sound",
        @"x-apple.systempreferences:com.apple.preference.network",
        @"x-apple.systempreferences:com.apple.preference.keyboard",
        @"x-apple.systempreferences:com.apple.preference.users",
        @"x-apple.systempreferences:com.apple.preference.security"
    ];
    int panesBuilt = 0;
    for (NSString *t in targets) {
        if ([self selectPaneByNameOrURL:t] && [self.detailScrollView documentView] != nil) {
            panesBuilt++;
        }
    }
    printf("SS_GUI_SMOKE_PANES=%s count=%d/8\n", (panesBuilt == 8) ? "PASS" : "FAIL", panesBuilt);
    if (panesBuilt != 8)
        fails++;

    /* 3. Exercise live search filtering */
    NSArray *dnsMatches = [self filteredPanesForQuery:@"dns"];
    NSArray *volMatches = [self filteredPanesForQuery:@"volume"];
    NSArray *hidMatches = [self filteredPanesForQuery:@"scroll"];
    NSArray *privMatches = [self filteredPanesForQuery:@"telemetry"];
    BOOL searchOk = (dnsMatches.count == 1 && volMatches.count == 1 && hidMatches.count == 1 &&
                     privMatches.count == 1);
    printf("SS_GUI_SMOKE_SEARCH=%s dns=%lu vol=%lu hid=%lu priv=%lu\n", searchOk ? "PASS" : "FAIL",
           (unsigned long)dnsMatches.count, (unsigned long)volMatches.count,
           (unsigned long)hidMatches.count, (unsigned long)privMatches.count);
    if (!searchOk)
        fails++;

    /* 4. Exercise Displays 15-second revert timer start + clean confirm/cancel */
    [self selectPaneByNameOrURL:@"displays"];
    SSDisplaysPaneController *dispCtrl =
        (SSDisplaysPaneController *)self.paneControllers[@"displays"];
    [dispCtrl triggerRevertTimerForPreviousMode:nil previousScale:1.0];
    BOOL timerStarted = (dispCtrl.isRevertTimerActive && dispCtrl.revertCountdownSeconds == 15);
    [dispCtrl confirmDisplayChange:nil];
    BOOL timerStopped = (!dispCtrl.isRevertTimerActive);
    printf("SS_GUI_SMOKE_REVERT_TIMER=%s started=%d stopped=%d\n",
           (timerStarted && timerStopped) ? "PASS" : "FAIL", timerStarted ? 1 : 0,
           timerStopped ? 1 : 0);
    if (!(timerStarted && timerStopped))
        fails++;

    /* 5. Verify deterministic 8-row sidebar center hit-testing */
    BOOL hitOk = [self verifySidebarRowHitTesting];
    printf("SS_GUI_SMOKE_SIDEBAR_HITTEST=%s\n", hitOk ? "PASS" : "FAIL");
    if (!hitOk)
        fails++;

    /* 6. Exercise live external theme notification sync (Light -> Dark -> Light, zero lag) */
    BOOL origDark = [SSTheme isDarkMode];
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), CFSTR("Dark"), kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [self _onDistributedThemeChanged:nil];
    BOOL darkImmediate = [SSTheme currentTheme].dark;

    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), NULL, kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [self _onDistributedThemeChanged:nil];
    BOOL lightImmediate = ![SSTheme currentTheme].dark;

    /* Restore original appearance preference */
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), origDark ? CFSTR("Dark") : NULL,
                          kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [self _onDistributedThemeChanged:nil];

    BOOL themeSyncOk = (darkImmediate && lightImmediate);
    printf("SS_GUI_SMOKE_THEME=%s dark_sync=%d light_sync=%d\n", themeSyncOk ? "PASS" : "FAIL",
           darkImmediate ? 1 : 0, lightImmediate ? 1 : 0);
    if (!themeSyncOk)
        fails++;

    /* 7. Verify displayScaleFactor readback returns valid 1.0 or 2.0 */
    double scale = [[SSBackend sharedBackend] displayScaleFactor];
    BOOL scaleOk = (scale == 1.0 || scale == 2.0);
    printf("SS_GUI_SMOKE_DISPLAY_SCALE=%s scale=%.1f\n", scaleOk ? "PASS" : "FAIL", scale);
    if (!scaleOk)
        fails++;

    /* 8. Verify Privacy Posture live toggle ON -> OFF updates immediately & leaves all 4 OFF */
    [self selectPaneByNameOrURL:@"privacy"];
    SSPrivacyPaneController *privCtrl = (SSPrivacyPaneController *)self.paneControllers[@"privacy"];
    SSBackend *be = [SSBackend sharedBackend];
    BOOL privDefaultOff = (![be isLocalAIEnabled] && ![be isLocationServicesEnabled] &&
                           ![be isDiagnosticsTelemetryEnabled] && ![be isCloudSyncEnabled] &&
                           [[privCtrl privacyPostureText]
                               isEqualToString:@"All optional services off (zero phone-home)"]);
    BOOL privOnOk = NO;
    BOOL privOffOk = NO;
    if (privCtrl && [privCtrl aiSwitch]) {
        [[privCtrl aiSwitch] performClick:nil];
        privOnOk =
            ([be isLocalAIEnabled] &&
             [[privCtrl privacyPostureText] isEqualToString:@"1 of 4 opt-in services enabled"]);
        [[privCtrl aiSwitch] performClick:nil];
        privOffOk = (![be isLocalAIEnabled] && ![be isLocationServicesEnabled] &&
                     ![be isDiagnosticsTelemetryEnabled] && ![be isCloudSyncEnabled] &&
                     [[privCtrl privacyPostureText]
                         isEqualToString:@"All optional services off (zero phone-home)"]);
    }
    BOOL privPostureOk = (privDefaultOff && privOnOk && privOffOk);
    printf("SS_GUI_SMOKE_PRIVACY_POSTURE=%s default_off=%d on_posture=%d off_posture=%d\n",
           privPostureOk ? "PASS" : "FAIL", privDefaultOff ? 1 : 0, privOnOk ? 1 : 0,
           privOffOk ? 1 : 0);
    if (!privPostureOk)
        fails++;

    /* 9. Rapid Light <-> Dark toggle + re-entrant dirty-bit guard (P1-LIVE-36) */
    [self selectPaneByNameOrURL:@"appearance"];
    BOOL rapidStepsOk = YES;
    BOOL rapidPanesOk = YES;
    BOOL rapidOrigDark = [SSTheme isDarkMode];
    for (int step = 0; step < 6; step++) {
        BOOL wantDark = ((step % 2) == 0);
        [[SSBackend sharedBackend] setDarkMode:wantDark];
        if ([SSTheme currentTheme].dark != wantDark) {
            rapidStepsOk = NO;
        }
        if ([self.detailScrollView documentView] == nil) {
            rapidPanesOk = NO;
        }
        NSClipView *clip = [self.detailScrollView contentView];
        if ([clip isKindOfClass:[NSClipView class]] && ![clip drawsBackground]) {
            rapidPanesOk = NO;
        }
    }
    /* Verify re-entrant theme call sets dirty flag instead of silently dropping */
    _applyingLocalTheme = YES;
    _localThemeReapplyNeeded = NO;
    [self _applyLocalThemeChangeNow];
    BOOL reentrantFlagged = _localThemeReapplyNeeded;
    _applyingLocalTheme = NO;
    _localThemeReapplyNeeded = NO;
    NSUInteger applyCountBefore = _themeApplyCount;
    [self _applyLocalThemeChangeNow];
    BOOL reentrantOk = (reentrantFlagged && _themeApplyCount > applyCountBefore &&
                        !_applyingLocalTheme && !_localThemeReapplyNeeded);
    [[SSBackend sharedBackend] setDarkMode:rapidOrigDark];
    BOOL rapidFinalOk = ([SSTheme currentTheme].dark == rapidOrigDark);
    BOOL rapidThemeOk = (rapidStepsOk && reentrantOk && rapidFinalOk && rapidPanesOk);
    printf("SS_GUI_SMOKE_RAPID_THEME=%s steps=%d reentrant=%d final=%d panes=%d\n",
           rapidThemeOk ? "PASS" : "FAIL", rapidStepsOk ? 1 : 0, reentrantOk ? 1 : 0,
           rapidFinalOk ? 1 : 0, rapidPanesOk ? 1 : 0);
    if (!rapidThemeOk)
        fails++;

    /* 10. Immediate click-to-flush without subsequent pointer motion (P1-LIVE-37) */
    NSUInteger flushBefore = _presentFlushCount;
    BOOL paneSwitchOk = NO;
    NSArray<NSView *> *clickRows = [self sidebarRowViews];
    for (NSView *rv in clickRows) {
        if ([[self paneIdentifierForSidebarRowView:rv] isEqualToString:@"displays"]) {
            [self sidebarRowClicked:(SSSidebarRowView *)rv];
            break;
        }
    }
    if ([self.currentPaneID isEqualToString:@"displays"] &&
        [self.detailScrollView documentView] != nil) {
        paneSwitchOk = YES;
    }
    NSUInteger flushDelta = _presentFlushCount - flushBefore;
    BOOL flushedOk = (![self.window isVisible]) || (flushDelta >= 1);
    BOOL idleClickOk = (paneSwitchOk && flushedOk);
    printf("SS_GUI_SMOKE_IDLE_CLICK_FLUSH=%s pane_switch=%d flushed=%d flushes=%lu\n",
           idleClickOk ? "PASS" : "FAIL", paneSwitchOk ? 1 : 0, flushedOk ? 1 : 0,
           (unsigned long)flushDelta);
    if (!idleClickOk)
        fails++;

    printf("SS_GUI_SMOKE_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

- (NSWindow *)mainWindow {
    if (!self.window) {
        [self _buildWindow];
    }
    return self.window;
}

- (NSArray<NSView *> *)sidebarRowViews {
    if (!self.window) {
        [self _buildWindow];
    }
    return [[self.sidebarListView subviews] copy] ?: @[];
}

- (NSString *)paneIdentifierForSidebarRowView:(NSView *)rowView {
    if ([rowView isKindOfClass:[SSSidebarRowView class]]) {
        return ((SSSidebarRowView *)rowView).paneIdentifier;
    }
    return nil;
}

- (NSView *)hitTestWindowPoint:(NSPoint)windowPoint {
    if (!self.window) {
        [self _buildWindow];
    }
    NSView *content = [self.window contentView];
    if (!content)
        return nil;
    NSPoint inSuper = [content superview]
                          ? [[content superview] convertPoint:windowPoint fromView:nil]
                          : windowPoint;
    return [content hitTest:inSuper];
}

- (BOOL)verifySidebarRowHitTesting {
    if (!self.window) {
        [self _buildWindow];
    }
    NSArray<NSString *> *expected = @[
        @"about", @"appearance", @"displays", @"sound", @"network", @"keyboard", @"users",
        @"privacy"
    ];
    NSArray<NSView *> *rows = [self sidebarRowViews];
    if (rows.count != expected.count)
        return NO;
    CGFloat prevY = 1e9;
    for (NSUInteger i = 0; i < rows.count; i++) {
        NSView *row = rows[i];
        NSRect b = [row bounds];
        NSPoint center = NSMakePoint(NSMidX(b), NSMidY(b));
        NSPoint winPt = [row convertPoint:center toView:nil];
        if (i > 0 && fabs((prevY - winPt.y) - 35.0) > 0.5) {
            return NO;
        }
        prevY = winPt.y;
        NSView *hit = [self hitTestWindowPoint:winPt];
        if (hit != row)
            return NO;
        NSString *pid = [self paneIdentifierForSidebarRowView:hit];
        if (![pid isEqualToString:expected[i]])
            return NO;
    }
    return YES;
}

- (void)_runSmokeTest {
    int rc = [self runSmokeTestSync];
    exit(rc);
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    (void)notification;
    if (_harmonyNotifyToken != -1) {
        notify_cancel(_harmonyNotifyToken);
        _harmonyNotifyToken = -1;
    }
    [[SSBackend sharedBackend] stopAudioPropertyListener];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
    CFPreferencesAppSynchronize(kCFPreferencesCurrentApplication);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end
