/* SPDX-License-Identifier: MPL-2.0 */
#import "SSAppController.h"
#import "SSPaneViews.h"
#import "SSBackend.h"
#import "SSTheme.h"
#import "SSGridView.h"
#import <CoreFoundation/CoreFoundation.h>
#import <eden/HarmonyMetrics.h>
#import <notify.h>
#import <stdatomic.h>
#import <unistd.h>

static NSString *const SSSelectPaneNotification = @"com.edenos.SystemSettings.SelectPane";
static NSString *const SSGridStateIdentifier = @"grid";

/* Four fixed bands (P8-DIFF-3 spatial grid; icons never move). */
static NSString *const kSSGroupTitles[4] = {@"Personal", @"Hardware", @"Network", @"System"};

@interface NSApplication (SSWakeSupport)
- (void)_wakeUp;
@end

@interface SSPrivacyPaneController (SSSmokeSupport)
- (NSSwitch *)aiSwitch;
- (NSString *)privacyPostureText;
@end

@implementation SSPaneDescriptor
@end

/* ---- Toolbar Navigation Button (Show All / Back / Forward) ---- */

typedef NS_ENUM(NSInteger, SSNavKind) {
    SSNavKindShowAll = 0,
    SSNavKindBack,
    SSNavKindForward,
};

@interface SSNavButtonView : NSView
@property (nonatomic, assign) SSNavKind navKind;
@property (nonatomic, assign) BOOL enabled;
@property (nonatomic, weak) id target;
@property (nonatomic, assign) SEL action;
/* EdenOS NSView has no accessibility category: our own stored label. */
@property (nonatomic, copy) NSString *accessibilityLabel;
@end

@implementation SSNavButtonView {
    NSString *_ssAccessibilityLabel;
}

@synthesize accessibilityLabel = _ssAccessibilityLabel;

- (BOOL)isOpaque {
    return NO;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    NSColor *glyph = self.enabled ? [NSColor labelColor] : [NSColor tertiaryLabelColor];
    NSColor *border = [NSColor separatorColor];
    NSColor *fill = [NSColor controlBackgroundColor];

    if (self.navKind == SSNavKindShowAll) {
        /* Text pill ("Show All"). */
        NSRect pill = NSInsetRect(b, 0.5, 0.5);
        NSBezierPath *outer = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:6.0 yRadius:6.0];
        [border setFill];
        [outer fill];
        NSBezierPath *inner = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(pill, 1.0, 1.0)
                                                              xRadius:5.0
                                                              yRadius:5.0];
        [fill setFill];
        [inner fill];
        NSString *title = self.accessibilityLabel ?: @"Show All";
        NSDictionary *attrs = @{
            NSFontAttributeName : SSUIFont(13.0, NSFontWeightMedium),
            NSForegroundColorAttributeName : glyph
        };
        NSSize tsz = [title sizeWithAttributes:attrs];
        [title drawAtPoint:NSMakePoint(floor(NSMidX(b) - tsz.width * 0.5),
                                       floor(NSMidY(b) - tsz.height * 0.5))
            withAttributes:attrs];
        return;
    }

    /* Joined Back/Forward segment: each view paints its half of one rounded
       pill; the forward half draws the single divider at the join. */
    CGFloat fullW = 2.0 * HM_SS_NAV_BTN_PT;
    CGFloat fullX = (self.navKind == SSNavKindBack) ? 0.0 : -HM_SS_NAV_BTN_PT;
    NSRect full = NSMakeRect(fullX + 0.5, 0.5, fullW - 1.0, b.size.height - 1.0);
    NSBezierPath *outer = [NSBezierPath bezierPathWithRoundedRect:full xRadius:6.0 yRadius:6.0];
    [border setFill];
    [outer fill];
    NSBezierPath *inner = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(full, 1.0, 1.0)
                                                          xRadius:5.0
                                                          yRadius:5.0];
    [fill setFill];
    [inner fill];

    if (self.navKind == SSNavKindForward) {
        [border setFill];
        NSRectFill(NSMakeRect(0.0, 5.0, 1.0, b.size.height - 10.0));
    }

    /* Filled chevron polygon (EdenOS NSBezierPath -stroke does not paint
       reliably, so the glyph is closed filled geometry). */
    CGFloat cx = NSMidX(b);
    CGFloat cy = NSMidY(b);
    CGFloat sgn = (self.navKind == SSNavKindBack) ? 1.0 : -1.0; /* tip toward -x or +x */
    CGFloat armX = cx + 4.0 * sgn;
    CGFloat tipX = cx - 4.0 * sgn;
    CGFloat innerTipX = cx - 0.6 * sgn;
    NSBezierPath *chev = [NSBezierPath bezierPath];
    [chev moveToPoint:NSMakePoint(armX, cy + 6.2)];
    [chev lineToPoint:NSMakePoint(tipX, cy)];
    [chev lineToPoint:NSMakePoint(armX, cy - 6.2)];
    [chev lineToPoint:NSMakePoint(armX, cy - 3.5)];
    [chev lineToPoint:NSMakePoint(innerTipX, cy)];
    [chev lineToPoint:NSMakePoint(armX, cy + 3.5)];
    [chev closePath];
    [glyph setFill];
    [chev fill];
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    (void)event;
    return YES;
}

- (void)mouseDown:(NSEvent *)event {
    (void)event;
    if (!self.enabled)
        return;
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

/* ---- Unified two-row header pieces ---- */

/* Row 2 of the continuous title-bar area: same fill as NSThemeFrame's
 * titlebar, with the one separator line below both rows. */
@interface SSToolbarView : SSFlippedView
@end

@implementation SSToolbarView

- (BOOL)isOpaque {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    [[SSTheme titlebarBackgroundColor] setFill];
    NSRectFill(b);
    [[NSColor separatorColor] setFill];
    NSRectFill(NSMakeRect(0.0, floor(b.size.height - 1.0), b.size.width, 1.0));
}

@end

/* Covers NSThemeFrame's own 1pt titlebar rule so rows 1 and 2 read as one
 * continuous header; the only line is the toolbar's bottom rule. Sits below
 * the content view in z-order and has no part in hit-testing. */
@interface SSTitlebarSeamView : NSView
@end

@implementation SSTitlebarSeamView

- (BOOL)isOpaque {
    return YES;
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[SSTheme titlebarBackgroundColor] setFill];
    NSRectFill([self bounds]);
}

- (NSView *)hitTest:(NSPoint)point {
    (void)point;
    return nil;
}

@end

/* ---- State Content Host (grid or page; keyboard entry point) ---- */

@interface SSAppController (SSKeyRouting)
- (BOOL)handleKeyDown:(NSEvent *)event;
@end

@interface SSStateContentView : SSFlippedView
@property (nonatomic, weak) SSAppController *keyController;
@end

@implementation SSStateContentView

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (void)keyDown:(NSEvent *)event {
    if (self.keyController && [self.keyController handleKeyDown:event]) {
        return;
    }
    [super keyDown:event];
}

@end

/* ---- Main Window Subclass (prevents focus-transition blanking & redundant redraws) ---- */

static void SSClearNeedsDisplayRecursive(NSView *view) {
    if (!view)
        return;
    [view setNeedsDisplay:NO];
    for (NSView *sub in [view subviews]) {
        SSClearNeedsDisplayRecursive(sub);
    }
}

@interface SSMainWindow : NSWindow
@property (nonatomic, assign) CFTimeInterval suppressRedundantDisplayUntil;
@property (nonatomic, assign) BOOL hasPresentedInitialFrame;
@property (nonatomic, assign) BOOL deferDisplayForPendingClick;
@property (nonatomic, assign) CFTimeInterval deferDisplayDeadline;
@property (nonatomic, assign) BOOL needsTitlebarPresent;
@property (nonatomic, assign) BOOL didPresentDuringMouseDown;
@property (nonatomic, assign) BOOL userInteracted;
@property (nonatomic, assign) BOOL forceFullBackgroundDisplay;
@property (nonatomic, assign) NSUInteger focusDeferSeq;
@property (nonatomic, assign) NSUInteger fullBackgroundDisplayCount;
- (void)clearBackgroundSubtreeNeedsDisplay;
- (void)paintTitlebarStripOnly;
@end

@implementation SSMainWindow

- (void)clearBackgroundSubtreeNeedsDisplay {
    NSView *content = [self contentView];
    NSView *bg = [content superview] ?: content;
    SSClearNeedsDisplayRecursive(bg);
    [self setViewsNeedDisplay:NO];
}

- (void)paintTitlebarStripOnly {
    if (![self isVisible])
        return;
    NSView *content = [self contentView];
    NSView *bg = [content superview];
    if (!bg)
        return;
    NSRect b = [bg bounds];
    CGFloat titleY = NSMaxY([content frame]);
    CGFloat titleH = b.size.height - titleY;
    if (titleH <= 0.5)
        return;
    NSRect titleRect = NSMakeRect(0.0, titleY, b.size.width, titleH);
    [bg displayRect:titleRect];
}

- (void)_deferTitlebarForFocusTransition {
    self.deferDisplayForPendingClick = YES;
    self.deferDisplayDeadline = CFAbsoluteTimeGetCurrent() + 0.035;
    self.needsTitlebarPresent = YES;
    NSUInteger seq = ++self.focusDeferSeq;
    __weak SSMainWindow *weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(35 * NSEC_PER_MSEC)),
                   dispatch_get_main_queue(), ^{
                       SSMainWindow *strongSelf = weakSelf;
                       if (!strongSelf || strongSelf.focusDeferSeq != seq)
                           return;
                       strongSelf.deferDisplayForPendingClick = NO;
                       strongSelf.deferDisplayDeadline = 0.0;
                       if (!strongSelf.needsTitlebarPresent)
                           return;
                       strongSelf.needsTitlebarPresent = NO;
                       if ([strongSelf isVisible]) {
                           [strongSelf disableFlushWindow];
                           [strongSelf paintTitlebarStripOnly];
                           [strongSelf enableFlushWindow];
                           [strongSelf flushWindow];
                           [strongSelf clearBackgroundSubtreeNeedsDisplay];
                       }
                   });
}

- (void)becomeKeyWindow {
    [super becomeKeyWindow];
    if (self.hasPresentedInitialFrame) {
        [self clearBackgroundSubtreeNeedsDisplay];
        [self _deferTitlebarForFocusTransition];
    }
}

- (void)becomeMainWindow {
    [super becomeMainWindow];
    if (self.hasPresentedInitialFrame) {
        [self clearBackgroundSubtreeNeedsDisplay];
        [self _deferTitlebarForFocusTransition];
    }
}

- (void)resignKeyWindow {
    [super resignKeyWindow];
    if (self.hasPresentedInitialFrame) {
        self.focusDeferSeq++;
        self.deferDisplayForPendingClick = NO;
        self.deferDisplayDeadline = 0.0;
        self.needsTitlebarPresent = NO;
        [self clearBackgroundSubtreeNeedsDisplay];
        if ([self isVisible]) {
            [self disableFlushWindow];
            [self paintTitlebarStripOnly];
            [self enableFlushWindow];
            [self flushWindow];
            [self clearBackgroundSubtreeNeedsDisplay];
        }
    }
}

- (void)resignMainWindow {
    [super resignMainWindow];
    if (self.hasPresentedInitialFrame) {
        [self clearBackgroundSubtreeNeedsDisplay];
        if ([self isVisible]) {
            [self disableFlushWindow];
            [self paintTitlebarStripOnly];
            [self enableFlushWindow];
            [self flushWindow];
            [self clearBackgroundSubtreeNeedsDisplay];
        }
    }
}

- (void)display {
    if (self.hasPresentedInitialFrame && !self.forceFullBackgroundDisplay) {
        self.fullBackgroundDisplayCount++;
    }
    [super display];
    if ([self isVisible]) {
        self.hasPresentedInitialFrame = YES;
    }
}

- (void)displayIfNeeded {
    if (self.suppressRedundantDisplayUntil > 0.0 &&
        CFAbsoluteTimeGetCurrent() < self.suppressRedundantDisplayUntil) {
        [self clearBackgroundSubtreeNeedsDisplay];
        return;
    }
    if (self.deferDisplayForPendingClick) {
        if (CFAbsoluteTimeGetCurrent() < self.deferDisplayDeadline) {
            return;
        }
        self.deferDisplayForPendingClick = NO;
        self.deferDisplayDeadline = 0.0;
    }
    if (self.hasPresentedInitialFrame && !self.forceFullBackgroundDisplay) {
        NSView *bg = [[self contentView] superview];
        if (bg && [bg needsDisplay]) {
            if ([self isVisible]) {
                [self disableFlushWindow];
                [self paintTitlebarStripOnly];
                [bg setNeedsDisplay:NO];
                [self enableFlushWindow];
                [self flushWindow];
            } else {
                [bg setNeedsDisplay:NO];
            }
        }
    }
    [super displayIfNeeded];
    if ([self isVisible]) {
        self.hasPresentedInitialFrame = YES;
    }
}

- (void)sendEvent:(NSEvent *)event {
    NSEventType et = [event type];
    if (et == NSEventTypeLeftMouseDown || et == NSEventTypeRightMouseDown ||
        et == NSEventTypeKeyDown) {
        self.userInteracted = YES;
    }
    if (et == NSEventTypeLeftMouseDown) {
        self.focusDeferSeq++;
        self.suppressRedundantDisplayUntil = 0.0;
        self.deferDisplayForPendingClick = NO;
        self.deferDisplayDeadline = 0.0;
        self.didPresentDuringMouseDown = NO;
        [super sendEvent:event];
        if (self.needsTitlebarPresent) {
            self.needsTitlebarPresent = NO;
            if (!self.didPresentDuringMouseDown && [self isVisible]) {
                [self disableFlushWindow];
                [self paintTitlebarStripOnly];
                [self enableFlushWindow];
                [self flushWindow];
                [self clearBackgroundSubtreeNeedsDisplay];
            }
        }
        return;
    }
    [super sendEvent:event];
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
@property (nonatomic, strong) SSFlippedView *contentRoot;
@property (nonatomic, strong) SSToolbarView *toolbarView;
@property (nonatomic, strong) SSNavButtonView *showAllButton;
@property (nonatomic, strong) SSNavButtonView *backButton;
@property (nonatomic, strong) SSNavButtonView *forwardButton;
@property (nonatomic, strong) SSTitlebarSeamView *titlebarSeamView;
@property (nonatomic, strong) NSSearchField *searchField;
@property (nonatomic, strong) SSStateContentView *stateContentView;
@property (nonatomic, strong) SSGridView *gridView;
@property (nonatomic, strong) SSFlippedView *tabStripView;
@property (nonatomic, strong) NSSegmentedControl *tabSegmentedControl;
@property (nonatomic, strong) NSScrollView *pageScrollView;

@property (nonatomic, strong) NSArray<SSPaneDescriptor *> *allPanes;
@property (nonatomic, strong)
    NSMutableDictionary<NSString *, SSBasePaneController *> *paneControllers;
@property (nonatomic, strong) NSMutableArray<NSString *> *historyStack;
@property (nonatomic, assign) NSUInteger historyIndex;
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
        _historyStack = [NSMutableArray arrayWithObject:SSGridStateIdentifier];
        _historyIndex = 0;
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
    pAbout.iconTint = [NSColor colorWithSRGBRed:0.290 green:0.306 blue:0.322 alpha:1.0];
    pAbout.keywords = @[
        @"general", @"about", @"hardware", @"cpu", @"memory", @"ram", @"storage", @"disk",
        @"kernel", @"version", @"architecture", @"model"
    ];
    pAbout.controllerClass = [SSAboutPaneController class];
    pAbout.groupIndex = 0;
    pAbout.iconKind = SSIconKindGeneral;

    SSPaneDescriptor *pAppear = [[SSPaneDescriptor alloc] init];
    pAppear.identifier = @"appearance";
    pAppear.title = @"Appearance";
    pAppear.symbolName = @"paintbrush";
    pAppear.iconGlyph = @"A";
    pAppear.iconTint = [NSColor colorWithSRGBRed:0.784 green:0.541 blue:0.180 alpha:1.0];
    pAppear.keywords = @[
        @"appearance", @"wallpaper", @"desktop", @"picture", @"theme", @"dark", @"light", @"mode",
        @"background"
    ];
    pAppear.controllerClass = [SSAppearancePaneController class];
    pAppear.groupIndex = 0;
    pAppear.iconKind = SSIconKindAppearance;

    SSPaneDescriptor *pPrivacy = [[SSPaneDescriptor alloc] init];
    pPrivacy.identifier = @"privacy";
    pPrivacy.title = @"Privacy & Security";
    pPrivacy.symbolName = @"lock.fill";
    pPrivacy.iconGlyph = @"P";
    pPrivacy.iconTint = [NSColor colorWithSRGBRed:0.122 green:0.478 blue:0.388 alpha:1.0];
    pPrivacy.keywords = @[
        @"privacy", @"security", @"ai", @"foundationmodels", @"on-device", @"location",
        @"diagnostics", @"telemetry", @"cloud", @"sync", @"opt-in"
    ];
    pPrivacy.controllerClass = [SSPrivacyPaneController class];
    pPrivacy.groupIndex = 0;
    pPrivacy.iconKind = SSIconKindPrivacy;

    SSPaneDescriptor *pDisp = [[SSPaneDescriptor alloc] init];
    pDisp.identifier = @"displays";
    pDisp.title = @"Displays";
    pDisp.symbolName = @"display";
    pDisp.iconGlyph = @"D";
    pDisp.iconTint = [NSColor colorWithSRGBRed:0.290 green:0.435 blue:0.647 alpha:1.0];
    pDisp.keywords = @[
        @"display", @"displays", @"screen", @"monitor", @"resolution", @"hidpi", @"retina",
        @"scale", @"refresh"
    ];
    pDisp.controllerClass = [SSDisplaysPaneController class];
    pDisp.groupIndex = 1;
    pDisp.iconKind = SSIconKindDisplays;

    SSPaneDescriptor *pSound = [[SSPaneDescriptor alloc] init];
    pSound.identifier = @"sound";
    pSound.title = @"Sound";
    pSound.symbolName = @"speaker.wave.2.fill";
    pSound.iconGlyph = @"S";
    pSound.iconTint = [NSColor colorWithSRGBRed:0.788 green:0.290 blue:0.290 alpha:1.0];
    pSound.keywords = @[
        @"sound", @"audio", @"volume", @"mute", @"speaker", @"output", @"coreaudio", @"alert",
        @"chime", @"decibel"
    ];
    pSound.controllerClass = [SSSoundPaneController class];
    pSound.groupIndex = 1;
    pSound.iconKind = SSIconKindSound;

    SSPaneDescriptor *pKB = [[SSPaneDescriptor alloc] init];
    pKB.identifier = @"keyboard";
    pKB.title = @"Keyboard & Mouse";
    pKB.symbolName = @"keyboard";
    pKB.iconGlyph = @"K";
    pKB.iconTint = [NSColor colorWithSRGBRed:0.337 green:0.357 blue:0.369 alpha:1.0];
    pKB.keywords = @[
        @"keyboard", @"mouse", @"trackpad", @"hid", @"scroll", @"natural", @"pointer", @"tracking",
        @"speed", @"repeat", @"delay"
    ];
    pKB.controllerClass = [SSKeyboardMousePaneController class];
    pKB.groupIndex = 1;
    pKB.iconKind = SSIconKindKeyboard;

    SSPaneDescriptor *pNet = [[SSPaneDescriptor alloc] init];
    pNet.identifier = @"network";
    pNet.title = @"Network & Wi-Fi";
    pNet.symbolName = @"wifi";
    pNet.iconGlyph = @"W";
    pNet.iconTint = [NSColor colorWithSRGBRed:0.204 green:0.702 blue:0.569 alpha:1.0];
    pNet.keywords = @[
        @"network", @"wifi", @"wi-fi", @"wireless", @"ethernet", @"en0", @"ip", @"ipv4", @"dns",
        @"router", @"resolv", @"ssid"
    ];
    pNet.controllerClass = [SSNetworkPaneController class];
    pNet.groupIndex = 2;
    pNet.iconKind = SSIconKindNetwork;

    SSPaneDescriptor *pUsers = [[SSPaneDescriptor alloc] init];
    pUsers.identifier = @"users";
    pUsers.title = @"Users & Login";
    pUsers.symbolName = @"person.2";
    pUsers.iconGlyph = @"U";
    pUsers.iconTint = [NSColor colorWithSRGBRed:0.420 green:0.545 blue:0.243 alpha:1.0];
    pUsers.keywords = @[
        @"users", @"user", @"account", @"login", @"password", @"autologin", @"uid", @"home",
        @"shell", @"auth"
    ];
    pUsers.controllerClass = [SSUsersPaneController class];
    pUsers.groupIndex = 3;
    pUsers.iconKind = SSIconKindUsers;

    SSPaneDescriptor *pDock = [[SSPaneDescriptor alloc] init];
    pDock.identifier = @"dock";
    pDock.title = @"Dock & Menu Bar";
    pDock.symbolName = @"dock.rectangle";
    pDock.iconGlyph = @"M";
    pDock.iconTint = [NSColor colorWithSRGBRed:0.220 green:0.490 blue:0.780 alpha:1.0];
    pDock.keywords = @[
        @"dock", @"menu bar", @"menubar", @"tile", @"size", @"autohide", @"magnification",
        @"position", @"orientation", @"bottom", @"left", @"right"
    ];
    pDock.controllerClass = [SSDockPaneController class];
    pDock.groupIndex = 0;
    pDock.iconKind = SSIconKindDock;

    SSPaneDescriptor *pBattery = [[SSPaneDescriptor alloc] init];
    pBattery.identifier = @"battery";
    pBattery.title = @"Battery & Power";
    pBattery.symbolName = @"battery.100";
    pBattery.iconGlyph = @"B";
    pBattery.iconTint = [NSColor colorWithSRGBRed:0.196 green:0.659 blue:0.357 alpha:1.0];
    pBattery.keywords = @[
        @"battery", @"power", @"energy", @"sleep", @"charging", @"adapter", @"cycle", @"health",
        @"lid", @"dim", @"brightness"
    ];
    pBattery.controllerClass = [SSPowerPaneController class];
    pBattery.groupIndex = 1;
    pBattery.iconKind = SSIconKindBattery;

    SSPaneDescriptor *pDateTime = [[SSPaneDescriptor alloc] init];
    pDateTime.identifier = @"datetime";
    pDateTime.title = @"Date & Time";
    pDateTime.symbolName = @"clock";
    pDateTime.iconGlyph = @"T";
    pDateTime.iconTint = [NSColor colorWithSRGBRed:0.365 green:0.396 blue:0.510 alpha:1.0];
    pDateTime.keywords = @[
        @"date", @"time", @"clock", @"timezone", @"time zone", @"24-hour", @"seconds", @"weekday",
        @"calendar"
    ];
    pDateTime.controllerClass = [SSDateTimePaneController class];
    pDateTime.groupIndex = 3;
    pDateTime.iconKind = SSIconKindDateTime;

    self.allPanes =
        @[ pAbout, pAppear, pPrivacy, pDock, pDisp, pSound, pKB, pBattery, pNet, pUsers, pDateTime ];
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
    if ([s containsString:@"battery"] || [s containsString:@"power"] ||
        [s containsString:@"energy"])
        return @"battery";
    if ([s containsString:@"datetime"] || [s containsString:@"date"] ||
        [s containsString:@"time"] || [s containsString:@"clock"] ||
        [s containsString:@"timezone"])
        return @"datetime";
    if ([s containsString:@"dock"] || [s containsString:@"menubar"] ||
        [s containsString:@"menu bar"])
        return @"dock";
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

- (NSString *)bestMatchPaneIdentifierForQuery:(NSString *)query {
    NSArray<SSPaneDescriptor *> *matches = [self filteredPanesForQuery:query];
    if (matches.count == 0)
        return nil;
    NSString *q = [[query ?: @"" lowercaseString]
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (q.length == 0)
        return ((SSPaneDescriptor *)matches[0]).identifier;
    /* Rank: title prefix > title contains > identifier > keyword; ties by grid order. */
    SSPaneDescriptor *best = nil;
    NSInteger bestScore = -1;
    for (SSPaneDescriptor *p in matches) {
        NSString *title = [p.title lowercaseString];
        NSInteger score = 0;
        if ([title hasPrefix:q]) {
            score = 4;
        } else if ([title containsString:q]) {
            score = 3;
        } else if ([[p.identifier lowercaseString] containsString:q]) {
            score = 2;
        } else {
            score = 1; /* matched via keyword */
        }
        if (score > bestScore) {
            bestScore = score;
            best = p;
        }
    }
    return best.identifier;
}

- (NSString *)activePaneIdentifier {
    NSString *state = self.historyStack[self.historyIndex];
    return [state isEqualToString:SSGridStateIdentifier] ? nil : state;
}

- (NSString *)currentPaneID {
    NSString *state = self.historyStack[self.historyIndex];
    return [state isEqualToString:SSGridStateIdentifier] ? nil : state;
}

- (NSString *)_stateIdentifier {
    return self.historyStack[self.historyIndex];
}

- (SSPaneDescriptor *)_descriptorForPaneID:(NSString *)paneID {
    for (SSPaneDescriptor *p in self.allPanes) {
        if ([p.identifier isEqualToString:paneID]) {
            return p;
        }
    }
    return nil;
}

/* ---- Menus (View: Show All / Back / Forward / Search + every page) ---- */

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

    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [editMenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [editMenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [editMenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [editMenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
    NSMenuItem *editItem = [[NSMenuItem alloc] initWithTitle:@"Edit" action:NULL keyEquivalent:@""];
    [editItem setSubmenu:editMenu];
    [mainMenu addItem:editItem];

    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    [viewMenu addItemWithTitle:@"Show All" action:@selector(showAllPages) keyEquivalent:@""];
    [viewMenu addItemWithTitle:@"Back" action:@selector(navigateBack) keyEquivalent:@"["];
    [viewMenu addItemWithTitle:@"Forward" action:@selector(navigateForward) keyEquivalent:@"]"];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    [viewMenu addItemWithTitle:@"Search" action:@selector(focusSearchField) keyEquivalent:@"f"];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    NSInteger key = 1;
    for (SSPaneDescriptor *p in self.allPanes) {
        NSMenuItem *item =
            [viewMenu addItemWithTitle:p.title
                                action:@selector(pageFromMenu:)
                         keyEquivalent:[NSString stringWithFormat:@"%ld", (long)key]];
        [item setRepresentedObject:p.identifier];
        key++;
    }
    NSMenuItem *viewItem = [[NSMenuItem alloc] initWithTitle:@"View" action:NULL keyEquivalent:@""];
    [viewItem setSubmenu:viewMenu];
    [mainMenu addItem:viewItem];

    [NSApp setMainMenu:mainMenu];
}

- (BOOL)validateMenuItem:(NSMenuItem *)menuItem {
    SEL action = [menuItem action];
    if (action == @selector(navigateBack)) {
        return (self.historyIndex > 0);
    }
    if (action == @selector(navigateForward)) {
        return (self.historyIndex + 1 < self.historyStack.count);
    }
    if (action == @selector(showAllPages)) {
        return ![self._stateIdentifier isEqualToString:SSGridStateIdentifier];
    }
    return YES;
}

- (void)showAboutPane:(id)sender {
    (void)sender;
    [self selectPaneByNameOrURL:@"about"];
}

- (void)pageFromMenu:(NSMenuItem *)sender {
    NSString *paneID = [sender representedObject];
    if (paneID.length > 0) {
        [self selectPaneByNameOrURL:paneID];
    }
}

- (void)showAllPages {
    [self _pushState:SSGridStateIdentifier];
}

- (void)navigateBack {
    if (self.historyIndex == 0)
        return;
    [self _navigateToHistoryIndex:self.historyIndex - 1];
}

- (void)navigateForward {
    if (self.historyIndex + 1 >= self.historyStack.count)
        return;
    [self _navigateToHistoryIndex:self.historyIndex + 1];
}

- (void)focusSearchField {
    if (!self.searchField || !self.window)
        return;
    [self.window makeFirstResponder:self.searchField];
}

/* ---- Window & grid construction ---- */

- (void)_buildWindow {
    SSTheme *th = [SSTheme currentTheme];
    CGFloat contentH = hm_ss_grid_content_h_pt();
    NSRect winRect = NSMakeRect(120, 100, HM_SS_WIN_WIDTH_PT, contentH + 28.0);
    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask |
                       NSResizableWindowMask;

    self.window = [[SSMainWindow alloc] initWithContentRect:winRect
                                                  styleMask:style
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
    [self.window setTitle:@"System Settings"];
    /* Programmatic setFrame: clamps to minSize in EdenOS AppKit: keep the floor
       below every fitted page frame so switching to a shorter page never pins
       the height and shifts the top edge. */
    [self.window setMinSize:NSMakeSize(HM_SS_WIN_WIDTH_PT, 360.0)];
    [self.window setDelegate:self];
    [SSTheme applyAppearanceToWindow:self.window];
    [self.window setBackgroundColor:th.windowBackground];

    NSView *content = [self.window contentView];
    NSRect cb = [content bounds];

    self.contentRoot = [[SSFlippedView alloc] initWithFrame:cb];
    self.contentRoot.fillColor = nil;
    [self.contentRoot setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [content addSubview:self.contentRoot];

    /* Header row 2 (below native titlebar row 1): joined Back/Forward,
       Show All text button, Search on the right. No page title here. */
    self.toolbarView =
        [[SSToolbarView alloc] initWithFrame:NSMakeRect(0, 0, cb.size.width, HM_SS_TOOLBAR_H_PT)];
    self.toolbarView.fillColor = nil;
    [self.toolbarView setAutoresizingMask:NSViewWidthSizable];
    [self.contentRoot addSubview:self.toolbarView];

    CGFloat navX = HM_SS_CONTENT_X_PT;
    CGFloat btnY = floor((HM_SS_TOOLBAR_H_PT - HM_SS_NAV_BTN_PT) * 0.5);
    self.backButton = [[SSNavButtonView alloc]
        initWithFrame:NSMakeRect(navX, btnY, HM_SS_NAV_BTN_PT, HM_SS_NAV_BTN_PT)];
    self.backButton.navKind = SSNavKindBack;
    self.backButton.enabled = NO;
    self.backButton.target = self;
    self.backButton.action = @selector(navigateBack);
    self.backButton.accessibilityLabel = @"Back";
    [self.toolbarView addSubview:self.backButton];

    self.forwardButton =
        [[SSNavButtonView alloc] initWithFrame:NSMakeRect(navX + HM_SS_NAV_BTN_PT, btnY,
                                                          HM_SS_NAV_BTN_PT, HM_SS_NAV_BTN_PT)];
    self.forwardButton.navKind = SSNavKindForward;
    self.forwardButton.enabled = NO;
    self.forwardButton.target = self;
    self.forwardButton.action = @selector(navigateForward);
    self.forwardButton.accessibilityLabel = @"Forward";
    [self.toolbarView addSubview:self.forwardButton];

    CGFloat showAllX = navX + 2.0 * HM_SS_NAV_BTN_PT + HM_SS_NAV_GAP_PT;
    self.showAllButton = [[SSNavButtonView alloc]
        initWithFrame:NSMakeRect(showAllX, btnY, HM_SS_SHOW_ALL_W_PT, HM_SS_NAV_BTN_PT)];
    self.showAllButton.navKind = SSNavKindShowAll;
    self.showAllButton.enabled = NO;
    self.showAllButton.target = self;
    self.showAllButton.action = @selector(showAllPages);
    self.showAllButton.accessibilityLabel = @"Show All";
    [self.toolbarView addSubview:self.showAllButton];

    CGFloat searchX = cb.size.width - HM_SS_CONTENT_X_PT - HM_SS_SEARCH_W_PT;
    self.searchField = [[NSSearchField alloc]
        initWithFrame:NSMakeRect(searchX, floor((HM_SS_TOOLBAR_H_PT - HM_SS_SEARCH_H_PT) * 0.5),
                                 HM_SS_SEARCH_W_PT, HM_SS_SEARCH_H_PT)];
    [[self.searchField cell] setPlaceholderString:@"Search"];
    [self.searchField setAutoresizingMask:NSViewMinXMargin];
    [self.searchField setTarget:self];
    [self.searchField setAction:@selector(searchFieldReturn:)];
    if ([self.searchField respondsToSelector:NSSelectorFromString(@"setAccessibilityLabel:")]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        [self.searchField performSelector:NSSelectorFromString(@"setAccessibilityLabel:")
                               withObject:@"Search"];
#pragma clang diagnostic pop
    }
    [self.toolbarView addSubview:self.searchField];

    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(searchTextDidChange:)
                                                 name:NSControlTextDidChangeNotification
                                               object:self.searchField];

    /* State content host below the toolbar (grid or page). */
    self.stateContentView =
        [[SSStateContentView alloc] initWithFrame:NSMakeRect(0, HM_SS_TOOLBAR_H_PT, cb.size.width,
                                                             cb.size.height - HM_SS_TOOLBAR_H_PT)];
    self.stateContentView.fillColor = nil;
    self.stateContentView.keyController = self;
    [self.stateContentView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [self.contentRoot addSubview:self.stateContentView];

    /* Cover NSThemeFrame's own titlebar rule with the titlebar fill so row 1
       (traffic lights + centred title) and row 2 flow as one header area. */
    NSView *frameView = [content superview];
    if (frameView) {
        self.titlebarSeamView = [[SSTitlebarSeamView alloc] initWithFrame:NSZeroRect];
        [frameView addSubview:self.titlebarSeamView positioned:NSWindowBelow relativeTo:content];
        [self _positionTitlebarSeam];
    }

    [self _buildGridView];
    [self _refreshToolbar];
}

- (void)_positionTitlebarSeam {
    if (!self.window || !self.titlebarSeamView)
        return;
    NSView *content = [self.window contentView];
    NSView *frameView = [content superview];
    if (!frameView)
        return;
    NSRect cf = [content frame];
    NSRect seam = NSMakeRect(0.0, NSMaxY(cf), NSWidth([frameView bounds]), 1.0);
    if (!NSEqualRects(seam, [self.titlebarSeamView frame])) {
        [self.titlebarSeamView setFrame:seam];
        [self.titlebarSeamView setNeedsDisplay:YES];
    }
}

- (void)_buildGridView {
    if (self.gridView)
        return;
    CGFloat gridH = hm_ss_grid_content_h_pt() - HM_SS_TOOLBAR_H_PT;
    self.gridView = [[SSGridView alloc] initWithFrame:NSMakeRect(0, 0, HM_SS_WIN_WIDTH_PT, gridH)];
    self.gridView.groupTitles =
        @[ kSSGroupTitles[0], kSSGroupTitles[1], kSSGroupTitles[2], kSSGroupTitles[3] ];
    for (SSPaneDescriptor *p in self.allPanes) {
        SSGridTileView *tile = [[SSGridTileView alloc]
            initWithFrame:NSMakeRect(hm_ss_tile_x_pt(0), hm_ss_tile_y_pt((unsigned)p.groupIndex),
                                     HM_SS_TILE_W_PT, HM_SS_TILE_H_PT)];
        tile.paneIdentifier = p.identifier;
        tile.title = p.title;
        tile.iconKind = (SSIconKind)p.iconKind;
        tile.iconTint = p.iconTint;
        tile.target = self;
        tile.action = @selector(gridTileClicked:);
        [self.gridView addTile:tile
                         group:(NSUInteger)p.groupIndex
                          slot:(NSUInteger)[self _slotIndexOfPane:p]];
    }
    [self.stateContentView addSubview:self.gridView];
}

- (NSUInteger)_slotIndexOfPane:(SSPaneDescriptor *)pane {
    NSUInteger slot = 0;
    for (SSPaneDescriptor *p in self.allPanes) {
        if (p == pane)
            break;
        if (p.groupIndex == pane.groupIndex)
            slot++;
    }
    return slot;
}

- (void)gridTileClicked:(SSGridTileView *)tile {
    NSString *paneID = [tile.paneIdentifier copy];
    if (paneID.length == 0)
        return;
    [self.gridView clearFocus];
    [self selectPaneByNameOrURL:paneID];
}

- (NSArray<NSView *> *)gridTileViews {
    if (!self.window) {
        [self _buildWindow];
    }
    return [self.gridView tiles] ?: @[];
}

- (NSString *)paneIdentifierForTileView:(NSView *)tileView {
    if ([tileView isKindOfClass:[SSGridTileView class]]) {
        return ((SSGridTileView *)tileView).paneIdentifier;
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

- (BOOL)verifyGridIconHitTesting {
    if (!self.window) {
        [self _buildWindow];
        [self _applyStateUI];
    }
    if (![self._stateIdentifier isEqualToString:SSGridStateIdentifier]) {
        [self showAllPages];
    }
    NSArray<NSView *> *tiles = [self gridTileViews];
    if (tiles.count != self.allPanes.count)
        return NO;
    for (NSUInteger i = 0; i < tiles.count; i++) {
        SSGridTileView *tile = (SSGridTileView *)tiles[i];
        NSRect b = [tile bounds];
        /* Centre and all four corners must resolve to this exact tile. */
        NSPoint probes[5] = {
            NSMakePoint(NSMidX(b), NSMidY(b)),
            NSMakePoint(NSMinX(b) + 1.0, NSMinY(b) + 1.0),
            NSMakePoint(NSMaxX(b) - 1.0, NSMinY(b) + 1.0),
            NSMakePoint(NSMinX(b) + 1.0, NSMaxY(b) - 1.0),
            NSMakePoint(NSMaxX(b) - 1.0, NSMaxY(b) - 1.0),
        };
        for (int k = 0; k < 5; k++) {
            NSPoint winPt = [tile convertPoint:probes[k] toView:nil];
            NSView *hit = [self hitTestWindowPoint:winPt];
            if (hit != tile)
                return NO;
        }
        NSString *pid = [self paneIdentifierForTileView:tile];
        if (![pid isEqualToString:((SSPaneDescriptor *)self.allPanes[i]).identifier])
            return NO;
    }
    return YES;
}

/* ---- State switching, history and window fitting ---- */

- (void)_pushState:(NSString *)stateIdentifier {
    if ([stateIdentifier isEqualToString:self._stateIdentifier])
        return;
    if (self.historyIndex + 1 < self.historyStack.count) {
        [self.historyStack
            removeObjectsInRange:NSMakeRange(self.historyIndex + 1,
                                             self.historyStack.count - self.historyIndex - 1)];
    }
    [self.historyStack addObject:stateIdentifier];
    self.historyIndex = self.historyStack.count - 1;
    [self _applyStateUI];
}

- (void)_navigateToHistoryIndex:(NSUInteger)index {
    if (index >= self.historyStack.count)
        return;
    self.historyIndex = index;
    [self _applyStateUI];
}

- (SSBasePaneController *)_controllerForPaneID:(NSString *)paneID {
    SSBasePaneController *ctrl = self.paneControllers[paneID];
    if (!ctrl) {
        SSPaneDescriptor *p = [self _descriptorForPaneID:paneID];
        if (p) {
            ctrl = [[p.controllerClass alloc] initWithWidth:HM_SS_WIN_WIDTH_PT];
            self.paneControllers[paneID] = ctrl;
        }
    }
    return ctrl;
}

- (BOOL)selectPaneByNameOrURL:(NSString *)paneOrURL {
    NSString *targetID = [self _normalizePaneID:paneOrURL];
    SSBasePaneController *ctrl = [self _controllerForPaneID:targetID];
    if (!ctrl)
        return NO;
    if ([targetID isEqualToString:self._stateIdentifier]) {
        /* Same page again: refresh it in place (links, notifications, menu). */
        [ctrl reloadData];
        if (self.pageScrollView) {
            NSView *paneView = [ctrl view];
            NSRect pf = paneView.frame;
            pf.size.width = [self.pageScrollView bounds].size.width;
            paneView.frame = pf;
            [self.pageScrollView setDocumentView:paneView];
        }
        [self _fitWindowToCurrentState];
        [self _presentViewsImmediately:@[ self.contentRoot ]];
        return YES;
    }
    SSBasePaneController *prev = [self _controllerForCurrentPaneID];
    if (prev != ctrl && [prev respondsToSelector:@selector(willDisappear)]) {
        [prev willDisappear];
    }
    [self _pushState:targetID];
    return YES;
}

- (SSBasePaneController *)_controllerForCurrentPaneID {
    NSString *paneID = [self currentPaneID];
    return paneID ? self.paneControllers[paneID] : nil;
}

- (void)_applyStateUI {
    if (!self.window)
        return;
    NSString *state = self._stateIdentifier;
    BOOL onGrid = [state isEqualToString:SSGridStateIdentifier];

    /* Tear down whichever surface is not wanted. */
    NSUInteger nextTabCount = 0;
    if (!onGrid) {
        SSBasePaneController *nextCtrl = [self _controllerForPaneID:state];
        nextTabCount = nextCtrl ? [nextCtrl tabCount] : 0;
    }
    if (onGrid) {
        [self.pageScrollView removeFromSuperview];
        self.pageScrollView = nil;
        [self.tabStripView removeFromSuperview];
        self.tabStripView = nil;
        self.tabSegmentedControl = nil;
    } else {
        [self.gridView removeFromSuperview];
        if (nextTabCount <= 1) {
            [self.tabStripView removeFromSuperview];
            self.tabStripView = nil;
            self.tabSegmentedControl = nil;
        }
    }

    if (onGrid) {
        [self _buildGridView];
        if (![self.gridView superview]) {
            [self.stateContentView addSubview:self.gridView];
        }
        NSRect scb = [self.stateContentView bounds];
        NSRect gf = [self.gridView frame];
        gf.size.width = scb.size.width;
        gf.size.height = scb.size.height;
        [self.gridView setFrame:gf];
        [self.gridView layoutTilesForWidth:scb.size.width];
        [self _refreshSearchDimming];
        [self.window setTitle:@"System Settings"];
        [self.stateContentView setNeedsDisplay:YES];
    } else {
        SSBasePaneController *ctrl = [self _controllerForPaneID:state];
        if (!ctrl)
            return;
        SSPaneDescriptor *desc = [self _descriptorForPaneID:state];
        CGFloat pageW = [self.stateContentView bounds].size.width;
        [ctrl updateLayoutForWidth:pageW];
        [ctrl reloadData];

        NSRect scb = [self.stateContentView bounds];
        NSUInteger tabCount = [ctrl tabCount];
        CGFloat tabStripH = (tabCount > 1) ? HM_SS_TAB_STRIP_H_PT : 0.0;

        if (tabCount > 1) {
            if (!self.tabStripView || self.tabSegmentedControl == nil) {
                self.tabStripView = [[SSFlippedView alloc]
                    initWithFrame:NSMakeRect(0, 0, scb.size.width, HM_SS_TAB_STRIP_H_PT)];
                self.tabStripView.fillColor = nil;
                self.tabStripView.autoresizingMask = NSViewWidthSizable;
                self.tabSegmentedControl = [[NSSegmentedControl alloc]
                    initWithFrame:NSMakeRect(HM_SS_CONTENT_X_PT, 4.0, 240.0, 26.0)];
                [self.tabSegmentedControl setSegmentCount:(NSInteger)tabCount];
                for (NSUInteger t = 0; t < tabCount; t++) {
                    [self.tabSegmentedControl setLabel:[ctrl tabTitleAtIndex:t]
                                            forSegment:(NSInteger)t];
                    [self.tabSegmentedControl setWidth:114.0 forSegment:(NSInteger)t];
                }
                [self.tabSegmentedControl setTarget:self];
                [self.tabSegmentedControl setAction:@selector(tabSegmentSelected:)];
                if ([self.tabSegmentedControl
                        respondsToSelector:NSSelectorFromString(@"setAccessibilityLabel:")]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
                    [self.tabSegmentedControl
                        performSelector:NSSelectorFromString(@"setAccessibilityLabel:")
                             withObject:@"Page sections"];
#pragma clang diagnostic pop
                }
                [self.tabStripView addSubview:self.tabSegmentedControl];
                [self.stateContentView addSubview:self.tabStripView];
            }
            [self.tabSegmentedControl setSelectedSegment:(NSInteger)[ctrl selectedTabIndex]];
        }

        if (!self.pageScrollView) {
            self.pageScrollView = [[NSScrollView alloc]
                initWithFrame:NSMakeRect(0, tabStripH, scb.size.width,
                                         MAX(0.0, scb.size.height - tabStripH))];
            [self.pageScrollView setHasVerticalScroller:YES];
            [self.pageScrollView setHasHorizontalScroller:NO];
            [self.pageScrollView setAutohidesScrollers:YES];
            [self.pageScrollView setBorderType:NSNoBorder];
            [self.pageScrollView setDrawsBackground:YES];
            [self.pageScrollView setBackgroundColor:[SSTheme currentTheme].detailBackground];
            [self.pageScrollView setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
            [self.stateContentView addSubview:self.pageScrollView];
        }
        NSRect psf =
            NSMakeRect(0, tabStripH, scb.size.width, MAX(0.0, scb.size.height - tabStripH));
        [self.pageScrollView setFrame:psf];

        NSView *paneView = [ctrl view];
        NSRect pf = paneView.frame;
        pf.size.width = [self.pageScrollView bounds].size.width;
        paneView.frame = pf;
        [self.pageScrollView setDocumentView:paneView];
        NSClipView *clip = [self.pageScrollView contentView];
        if ([clip isKindOfClass:[NSClipView class]]) {
            [clip setDrawsBackground:YES];
            [clip setBackgroundColor:[SSTheme currentTheme].detailBackground];
        }
        /* Page name lives only in the window title (no toolbar/page header). */
        [self.window setTitle:desc.title ?: @"System Settings"];
        [self.stateContentView setNeedsDisplay:YES];
    }

    [self _refreshToolbar];
    [self _fitWindowToCurrentState];
    [self _presentViewsImmediately:@[ self.contentRoot ]];
    if (self.window && [self.window firstResponder] != self.searchField &&
        [[self.window firstResponder] isKindOfClass:[NSView class]]) {
        [self.window makeFirstResponder:self.stateContentView];
    }
    if (getenv("SS_VF6E_READY_MARKER")) {
        printf("SS_VF6E_PANE_READY=%s\n", onGrid ? "grid" : [self currentPaneID].UTF8String);
        fflush(stdout);
    }
}

- (void)tabSegmentSelected:(NSSegmentedControl *)sender {
    NSString *paneID = [self currentPaneID];
    SSBasePaneController *ctrl = paneID ? self.paneControllers[paneID] : nil;
    if (!ctrl)
        return;
    [ctrl selectTabIndex:(NSUInteger)[sender selectedSegment]];
    [ctrl reloadData];
    NSView *paneView = [ctrl view];
    NSRect pf = paneView.frame;
    pf.size.width = [self.pageScrollView bounds].size.width;
    paneView.frame = pf;
    [self.pageScrollView setDocumentView:paneView];
    [self _fitWindowToCurrentState];
    [self _presentViewsImmediately:@[ self.contentRoot ]];
}

- (void)_refreshToolbar {
    BOOL onGrid = [self._stateIdentifier isEqualToString:SSGridStateIdentifier];
    self.showAllButton.enabled = !onGrid;
    self.backButton.enabled = (self.historyIndex > 0);
    self.forwardButton.enabled = (self.historyIndex + 1 < self.historyStack.count);
    [self.showAllButton setNeedsDisplay:YES];
    [self.backButton setNeedsDisplay:YES];
    [self.forwardButton setNeedsDisplay:YES];
    [self.toolbarView setNeedsDisplay:YES];
    [self.titlebarSeamView setNeedsDisplay:YES];
}

- (CGFloat)_fittedContentHeightForCurrentState {
    NSString *state = self._stateIdentifier;
    if ([state isEqualToString:SSGridStateIdentifier])
        return hm_ss_grid_content_h_pt();
    SSBasePaneController *ctrl = [self _controllerForPaneID:state];
    if (!ctrl)
        return hm_ss_grid_content_h_pt();
    NSUInteger tabCount = [ctrl tabCount];
    CGFloat tabStripH = (tabCount > 1) ? HM_SS_TAB_STRIP_H_PT : 0.0;
    return hm_ss_page_content_h_pt([ctrl view].frame.size.height, tabStripH);
}

- (CGFloat)windowContentHeightForCurrentState {
    return [self _fittedContentHeightForCurrentState];
}

/* The top-left corner stays put and the window stays fully on screen. */
- (void)_fitWindowToCurrentState {
    if (!self.window)
        return;
    /* #150 (2)/(5): a zoomed/maximized Settings window keeps its full frame
       while switching panes, Show All, Back or Forward. */
    if ([self.window isZoomed])
        return;
    CGFloat wantContentH = [self _fittedContentHeightForCurrentState];
    NSRect f = [self.window frame];
    NSRect contentRect = [self.window contentRectForFrameRect:f];
    CGFloat titleH = f.size.height - contentRect.size.height;
    if (titleH <= 0.0 || titleH > 80.0)
        titleH = 28.0;

    /* Pathologically long pages cap so the whole frame (including the native
       titlebar) stays inside the work area; the page scrolls inside (P8-DIFF-3). */
    NSScreen *scr = [self.window screen] ?: [NSScreen mainScreen];
    CGFloat cappedContentH = wantContentH;
    if (scr) {
        NSRect vis = [scr visibleFrame];
        CGFloat maxContentH = vis.size.height - titleH;
        if (cappedContentH > maxContentH) {
            cappedContentH = MAX(120.0, floor(maxContentH));
        }
    }
    CGFloat newFrameH = cappedContentH + titleH;
    if (fabs(newFrameH - f.size.height) < 0.5)
        return;

    NSRect nf = f;
    nf.origin.y = NSMaxY(f) - newFrameH;
    nf.size.height = newFrameH;

    if (scr) {
        NSRect vis = [scr visibleFrame];
        if (NSMaxY(nf) > NSMaxY(vis))
            nf.origin.y = NSMaxY(vis) - nf.size.height;
        if (NSMinY(nf) < NSMinY(vis))
            nf.origin.y = NSMinY(vis);
        if (NSMinX(nf) < NSMinX(vis))
            nf.origin.x = NSMinX(vis);
        if (NSMaxX(nf) > NSMaxX(vis))
            nf.origin.x = NSMaxX(vis) - nf.size.width;
    }
    [self.window setFrame:nf display:YES];
    /* Resizing re-exposes the native titlebar strip; repaint NSThemeFrame
       chrome directly (EdenOS leaves it black otherwise). */
    if ([self.window isKindOfClass:[SSMainWindow class]]) {
        [(SSMainWindow *)self.window paintTitlebarStripOnly];
    }
}

- (void)windowDidResize:(NSNotification *)notification {
    (void)notification;
    if (!self.contentRoot)
        return;
    [self _positionTitlebarSeam];
    [self.toolbarView setNeedsDisplay:YES];
    NSRect cb = [[self.window contentView] bounds];
    [self.contentRoot setFrame:cb];
    if ([self._stateIdentifier isEqualToString:SSGridStateIdentifier] && self.gridView) {
        NSRect gf =
            NSMakeRect(0, HM_SS_TOOLBAR_H_PT, cb.size.width, cb.size.height - HM_SS_TOOLBAR_H_PT);
        [self.stateContentView setFrame:gf];
        [self.gridView setFrame:NSMakeRect(0, 0, gf.size.width, gf.size.height)];
        [self.gridView layoutTilesForWidth:gf.size.width];
    } else if (self.pageScrollView) {
        NSRect gf =
            NSMakeRect(0, HM_SS_TOOLBAR_H_PT, cb.size.width, cb.size.height - HM_SS_TOOLBAR_H_PT);
        [self.stateContentView setFrame:gf];
        CGFloat tabStripH = (self.tabStripView) ? HM_SS_TAB_STRIP_H_PT : 0.0;
        [self.pageScrollView
            setFrame:NSMakeRect(0, tabStripH, gf.size.width, MAX(0.0, gf.size.height - tabStripH))];
        SSBasePaneController *ctrl = [self _controllerForCurrentPaneID];
        if (ctrl) {
            [ctrl updateLayoutForWidth:gf.size.width];
            NSView *paneView = [ctrl view];
            NSRect pf = paneView.frame;
            pf.size.width = [self.pageScrollView bounds].size.width;
            paneView.frame = pf;
        }
    }
    if ([self.window isKindOfClass:[SSMainWindow class]]) {
        SSMainWindow *mw = (SSMainWindow *)self.window;
        mw.forceFullBackgroundDisplay = YES;
        [self _presentViewsImmediately:@[ self.contentRoot ]];
        mw.forceFullBackgroundDisplay = NO;
        [mw paintTitlebarStripOnly];
    }
}

/* ---- Search ---- */

- (void)searchFieldReturn:(id)sender {
    (void)sender;
    NSString *best = [self bestMatchPaneIdentifierForQuery:[self.searchField stringValue]];
    if (best.length == 0)
        return;
    [self.searchField setStringValue:@""];
    self.searchQuery = @"";
    [self _refreshSearchDimming];
    [self selectPaneByNameOrURL:best];
}

- (void)searchTextDidChange:(NSNotification *)note {
    (void)note;
    self.searchQuery = [self.searchField stringValue] ?: @"";
    [self _refreshSearchDimming];
    [self _presentViewsImmediately:@[ self.gridView ]];
}

- (void)_refreshSearchDimming {
    if (!self.gridView)
        return;
    NSString *q = [[self.searchQuery ?: @"" lowercaseString]
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (q.length == 0) {
        [self.gridView setTilesDimmed:NO exceptIdentifiers:nil];
        self.gridView.showsNoResults = NO;
        return;
    }
    NSArray<SSPaneDescriptor *> *matches = [self filteredPanesForQuery:q];
    if (matches.count == 0) {
        NSMutableSet<NSString *> *empty = [NSMutableSet set];
        [self.gridView setTilesDimmed:YES exceptIdentifiers:empty];
        self.gridView.showsNoResults = YES;
        return;
    }
    NSMutableSet<NSString *> *ids = [NSMutableSet set];
    for (SSPaneDescriptor *p in matches) {
        [ids addObject:p.identifier];
    }
    [self.gridView setTilesDimmed:YES exceptIdentifiers:ids];
    self.gridView.showsNoResults = NO;
}

/* ---- Keyboard: arrows, Return, Escape (full keyboard use) ---- */

- (BOOL)handleKeyDown:(NSEvent *)event {
    NSString *chars = [event charactersIgnoringModifiers];
    if (chars.length == 0)
        return NO;
    unichar key = [chars characterAtIndex:0];

    if (key == 27 /* Escape */) {
        if ([self._stateIdentifier isEqualToString:SSGridStateIdentifier]) {
            if (self.searchQuery.length > 0) {
                [self.searchField setStringValue:@""];
                self.searchQuery = @"";
                [self _refreshSearchDimming];
                [self _presentViewsImmediately:@[ self.gridView ]];
                return YES;
            }
            return NO;
        }
        [self navigateBack];
        return YES;
    }

    if (![self._stateIdentifier isEqualToString:SSGridStateIdentifier])
        return NO;

    switch (key) {
    case NSLeftArrowFunctionKey:
        [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:0 lateral:-1];
        return YES;
    case NSRightArrowFunctionKey:
        [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:0 lateral:1];
        return YES;
    case NSUpArrowFunctionKey:
        [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:-1 lateral:0];
        return YES;
    case NSDownArrowFunctionKey:
        [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:1 lateral:0];
        return YES;
    case '\r':
    case '\n': {
        SSGridTileView *tile = [self.gridView focusedTile];
        if (!tile) {
            tile = [self.gridView firstNonDimmedTile];
        }
        if (tile && !tile.dimmed && tile.paneIdentifier.length > 0) {
            [self selectPaneByNameOrURL:tile.paneIdentifier];
            return YES;
        }
        return NO;
    }
    default:
        return NO;
    }
}

/* ---- Present helpers (suppress redundant full-window repaints) ---- */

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

- (void)_clearRedundantDisplaySuppression {
    if ([self.window isKindOfClass:[SSMainWindow class]]) {
        SSMainWindow *mw = (SSMainWindow *)self.window;
        mw.focusDeferSeq++;
        mw.suppressRedundantDisplayUntil = 0.0;
        mw.deferDisplayForPendingClick = NO;
        mw.deferDisplayDeadline = 0.0;
    }
}

- (void)_presentWindowImmediately {
    if (!self.window)
        return;
    [self _clearRedundantDisplaySuppression];
    SSMainWindow *mw =
        [self.window isKindOfClass:[SSMainWindow class]] ? (SSMainWindow *)self.window : nil;
    if (mw) {
        mw.needsTitlebarPresent = NO;
        mw.didPresentDuringMouseDown = YES;
    }
    [SSTheme applyAppearanceToWindow:self.window];
    if ([self.window isVisible]) {
        if (mw && mw.hasPresentedInitialFrame && !mw.forceFullBackgroundDisplay) {
            [self.window disableFlushWindow];
            [mw paintTitlebarStripOnly];
            [self.contentRoot display];
            [self.window enableFlushWindow];
            [self.window flushWindow];
            [mw clearBackgroundSubtreeNeedsDisplay];
        } else {
            [[self.window contentView] setNeedsDisplay:YES];
            [self.contentRoot setNeedsDisplay:YES];
            [self.window display];
            if (mw) {
                mw.hasPresentedInitialFrame = YES;
                [mw clearBackgroundSubtreeNeedsDisplay];
            } else {
                [self.window setViewsNeedDisplay:NO];
            }
        }
        _presentFlushCount++;
        [self _wakeMainRunLoop];
    }
}

- (void)_presentViewsImmediately:(NSArray<NSView *> *)views {
    if (!self.window)
        return;
    SSMainWindow *mw =
        [self.window isKindOfClass:[SSMainWindow class]] ? (SSMainWindow *)self.window : nil;
    if (mw) {
        mw.didPresentDuringMouseDown = YES;
    }
    [self _clearRedundantDisplaySuppression];
    if (![self.window isVisible])
        return;
    NSAppearance *app = [SSTheme currentAppearance];
    if (app) {
        [NSAppearance setCurrentAppearance:app];
    }
    [self.window disableFlushWindow];
    if (mw && mw.needsTitlebarPresent) {
        mw.needsTitlebarPresent = NO;
        [mw paintTitlebarStripOnly];
    }
    for (NSView *v in views) {
        if (v && [v window] == self.window) {
            [v display];
        }
    }
    [self.window enableFlushWindow];
    [self.window flushWindow];
    if (mw) {
        mw.hasPresentedInitialFrame = YES;
        [mw clearBackgroundSubtreeNeedsDisplay];
    } else {
        [self.window setViewsNeedDisplay:NO];
    }
    _presentFlushCount++;
    [self _wakeMainRunLoop];
}

/* ---- Theme sync ---- */

- (void)_onDistributedThemeChanged:(NSNotification *)note {
    (void)note;
    if ([NSThread isMainThread]) {
        atomic_store(&_distributedThemeRefreshPending, false);
        NSUInteger before = _themeApplyCount;
        [SSTheme refreshFromSystem];
        if (_themeApplyCount == before && self.window && !_applyingLocalTheme) {
            [self.window setViewsNeedDisplay:NO];
            if ([self.window isKindOfClass:[SSMainWindow class]]) {
                ((SSMainWindow *)self.window).suppressRedundantDisplayUntil =
                    CFAbsoluteTimeGetCurrent() + 0.15;
            }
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
            if ([strongSelf.window isKindOfClass:[SSMainWindow class]]) {
                ((SSMainWindow *)strongSelf.window).suppressRedundantDisplayUntil =
                    CFAbsoluteTimeGetCurrent() + 0.15;
            }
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
        NSString *lower = [pane lowercaseString];
        __weak SSAppController *weakSelf = self;
        void (^navigate)(void) = ^{
            [weakSelf selectPaneByNameOrURL:pane];
        };
        /* External drivers can also ask for the grid itself (P8-DIFF-3). */
        if ([lower isEqualToString:@"grid"] || [lower isEqualToString:@"showall"] ||
            [lower isEqualToString:@"show all"]) {
            navigate = ^{
                [weakSelf showAllPages];
            };
        }
        dispatch_async(dispatch_get_main_queue(), navigate);
        [self _wakeMainRunLoop];
    }
}

- (void)_applyLocalThemeChangeNow {
    if (_applyingLocalTheme) {
        _localThemeReapplyNeeded = YES;
        return;
    }
    _applyingLocalTheme = YES;
    {
        SEL refSel = NSSelectorFromString(@"_refreshSystemAppearance");
        if ([NSAppearance respondsToSelector:refSel]) {
            ((void (*)(id, SEL))[(id)[NSAppearance class] methodForSelector:refSel])(
                [NSAppearance class], refSel);
        }
    }
    NSUInteger pass = 0;
    SSTheme *th = nil;
    do {
        _localThemeReapplyNeeded = NO;
        pass++;
        _themeApplyCount++;
        th = [SSTheme currentTheme];
        [SSTheme applyAppearanceToWindow:self.window];
        [self.window setBackgroundColor:th.windowBackground];
        [self.titlebarSeamView setNeedsDisplay:YES];
        [self.toolbarView setNeedsDisplay:YES];
        if (self.pageScrollView) {
            [self.pageScrollView setDrawsBackground:YES];
            [self.pageScrollView setBackgroundColor:th.detailBackground];
            NSClipView *clip = [self.pageScrollView contentView];
            if ([clip isKindOfClass:[NSClipView class]]) {
                [clip setDrawsBackground:YES];
                [clip setBackgroundColor:th.detailBackground];
            }
        }
        NSString *paneID = [self currentPaneID];
        if (paneID) {
            SSBasePaneController *cur = self.paneControllers[paneID];
            if (cur) {
                [cur applyTheme];
                if (self.pageScrollView && [self.pageScrollView documentView] != [cur view]) {
                    NSView *paneView = [cur view];
                    NSRect pf = paneView.frame;
                    pf.size.width = [self.pageScrollView bounds].size.width;
                    paneView.frame = pf;
                    [self.pageScrollView setDocumentView:paneView];
                }
            }
        }
        [self _fitWindowToCurrentState]; /* heights change with theme (fonts, cards) */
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

/* ---- NSApplicationDelegate ---- */

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    [SSTheme refreshFromSystem];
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

    /* The grid is the default view; an explicit pane (link, notification or
       --pane/--url) opens that page directly with the grid one Back away. */
    if (self.initialPaneIdentifier.length > 0) {
        [self selectPaneByNameOrURL:self.initialPaneIdentifier];
    }
    [self _applyStateUI];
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
    [SSTheme applyAppearanceToWindow:self.window];
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeFirstResponder:self.stateContentView];
    if ([self.window isKindOfClass:[SSMainWindow class]]) {
        SSMainWindow *mw = (SSMainWindow *)self.window;
        /* The first frame must be a full-window display so NSThemeFrame paints
           the native titlebar chrome (paintTitlebarStripOnly alone cannot). */
        mw.hasPresentedInitialFrame = NO;
        mw.needsTitlebarPresent = NO;
        mw.focusDeferSeq++;
        mw.deferDisplayForPendingClick = NO;
        mw.deferDisplayDeadline = 0.0;
        [self _presentWindowImmediately];
    } else {
        [self _presentWindowImmediately];
    }
    if (getenv("SS_VF6E_READY_MARKER")) {
        NSString *pane = [self currentPaneID];
        printf("SS_VF6E_LAUNCH_READY=%s\n", pane ? pane.UTF8String : "grid");
        fflush(stdout);
    }

    if (self.smokeTestMode) {
        [self performSelector:@selector(_runSmokeTest) withObject:nil afterDelay:0.25];
    }
}

- (NSWindow *)mainWindow {
    if (!self.window) {
        [self _buildWindow];
        [self _applyStateUI];
    }
    return self.window;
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

- (void)_runSmokeTest {
    int rc = [self runSmokeTestSync];
    exit(rc);
}

static BOOL SSViewTreeHasPageTitle(NSView *view, NSString *title) {
    for (NSView *sub in [view subviews]) {
        if ([sub isKindOfClass:[NSTextField class]]) {
            NSTextField *tf = (NSTextField *)sub;
            if ([[tf stringValue] isEqualToString:title] && [[tf font] pointSize] >= 19.0) {
                return YES;
            }
        }
        if (SSViewTreeHasPageTitle(sub, title))
            return YES;
    }
    return NO;
}

/* ---- Smoke test (host-safe headless; drives every grid behaviour) ---- */

static BOOL SSViewTreeHasAction(NSView *view, SEL action) {
    if ([view isKindOfClass:[NSControl class]] && [(NSControl *)view action] == action)
        return YES;
    for (NSView *sub in [view subviews]) {
        if (SSViewTreeHasAction(sub, action))
            return YES;
    }
    return NO;
}

static void SSInspectUsersControls(NSView *view, NSButton **outButton, NSSwitch **outSwitch,
                                   NSUInteger *outCaptions) {
    for (NSView *sub in [view subviews]) {
        if ([sub isKindOfClass:[NSButton class]] &&
            [[(NSButton *)sub title] isEqualToString:@"Change Password..."]) {
            *outButton = (NSButton *)sub;
        }
        if ([sub isKindOfClass:[NSSwitch class]]) {
            *outSwitch = (NSSwitch *)sub;
        }
        if ([sub isKindOfClass:[NSTextField class]]) {
            NSString *text = [(NSTextField *)sub stringValue] ?: @"";
            if ([text rangeOfString:@"administrator privileges"].location != NSNotFound)
                (*outCaptions)++;
        }
        SSInspectUsersControls(sub, outButton, outSwitch, outCaptions);
    }
}

/* Vertical centre (in bitmap pixel rows) of the ink drawn in one column range.
 * The probe card is filled with a flat colour, so any pixel that differs from
 * the background sample is text ink. */
static CGFloat SSRowInkCenterY(const unsigned char *px, NSInteger bpr, NSInteger x0, NSInteger x1,
                               NSInteger h, const unsigned char bg[3], BOOL *found) {
    NSInteger minY = h, maxY = -1;
    for (NSInteger y = 0; y < h; y++) {
        const unsigned char *row = px + y * bpr;
        NSInteger hits = 0;
        for (NSInteger x = x0; x < x1; x++) {
            const unsigned char *p = row + x * 4;
            int d = abs((int)p[0] - (int)bg[0]) + abs((int)p[1] - (int)bg[1]) +
                    abs((int)p[2] - (int)bg[2]);
            if (d > 90)
                hits++;
        }
        if (hits >= 2) {
            if (y < minY)
                minY = y;
            if (y > maxY)
                maxY = y;
        }
    }
    *found = (maxY >= minY);
    return *found ? (CGFloat)(minY + maxY) * 0.5 : 0.0;
}

- (int)runSmokeTestSync {
    if (!self.window) {
        [self _buildWindow];
        [self _applyStateUI];
    }
    if ([NSApp mainMenu] == nil) {
        [self _buildMainMenu];
    }
    int fails = 0;

    /* 1. Grid default window: 640-wide, grid state, non-blank title. */
    NSRect cb = [[self.window contentView] bounds];
    BOOL gridState = ([self activePaneIdentifier] == nil);
    BOOL winOk = (gridState && fabs(cb.size.width - HM_SS_WIN_WIDTH_PT) < 0.5 &&
                  fabs(cb.size.height - hm_ss_grid_content_h_pt()) < 0.5 &&
                  [[self.window title] isEqualToString:@"System Settings"]);
    printf("SS_GUI_SMOKE_WINDOW=%s w=%.0f h=%.0f\n", winOk ? "PASS" : "FAIL", cb.size.width,
           cb.size.height);
    if (!winOk)
        fails++;

    /* 2. Exercise all 8 pages via pane name + URL scheme. */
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
        if ([self selectPaneByNameOrURL:t] && self.pageScrollView != nil &&
            [self.pageScrollView documentView] != nil) {
            panesBuilt++;
        }
    }
    printf("SS_GUI_SMOKE_PANES=%s count=%d/8\n", (panesBuilt == 8) ? "PASS" : "FAIL", panesBuilt);
    if (panesBuilt != 8)
        fails++;

    /* 3. Live search filtering + no-match handling + best match ranking. */
    NSArray *dnsMatches = [self filteredPanesForQuery:@"dns"];
    NSArray *volMatches = [self filteredPanesForQuery:@"volume"];
    NSArray *hidMatches = [self filteredPanesForQuery:@"scroll"];
    NSArray *privMatches = [self filteredPanesForQuery:@"telemetry"];
    BOOL countsOk = (dnsMatches.count == 1 && volMatches.count == 1 && hidMatches.count == 1 &&
                     privMatches.count == 1);
    BOOL bestOk = ([[self bestMatchPaneIdentifierForQuery:@"displ"] isEqualToString:@"displays"] &&
                   [[self bestMatchPaneIdentifierForQuery:@"wall"] isEqualToString:@"appearance"]);
    [self showAllPages];
    self.searchQuery = @"zzzz-no-page";
    [self _refreshSearchDimming];
    BOOL noMatchShown = self.gridView.showsNoResults;
    NSUInteger dimmedCount = 0;
    for (SSGridTileView *tile in [self.gridView tiles]) {
        if (tile.dimmed)
            dimmedCount++;
    }
    BOOL noMatchOk = (noMatchShown && dimmedCount == 8);
    self.searchQuery = @"";
    [self _refreshSearchDimming];
    BOOL clearOk = !self.gridView.showsNoResults && [self.gridView tiles][0].dimmed == NO;
    BOOL searchOk = (countsOk && bestOk && noMatchOk && clearOk);
    printf("SS_GUI_SMOKE_SEARCH=%s dns=%lu vol=%lu hid=%lu priv=%lu best=%d nomatch=%d\n",
           searchOk ? "PASS" : "FAIL", (unsigned long)dnsMatches.count,
           (unsigned long)volMatches.count, (unsigned long)hidMatches.count,
           (unsigned long)privMatches.count, bestOk ? 1 : 0, noMatchOk ? 1 : 0);
    if (!searchOk)
        fails++;

    /* 4. Displays 15-second revert timer start + clean confirm/cancel. */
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

    /* 4b. Brightness slider is present only when a display reports brightness. */
    BOOL brSupported = [[SSBackend sharedBackend] brightnessSupported];
    BOOL brSlider = SSViewTreeHasAction(dispCtrl.rootView, @selector(brightnessChanged:));
    BOOL brVisibilityOk = (brSlider == brSupported);
    printf("SS_GUI_SMOKE_BRIGHTNESS_VISIBILITY=%s supported=%d slider=%d\n",
           brVisibilityOk ? "PASS" : "FAIL", brSupported ? 1 : 0, brSlider ? 1 : 0);
    if (!brVisibilityOk)
        fails++;

    /* 5. Deterministic 8-tile grid centre+corner hit-testing. */
    BOOL hitOk = [self verifyGridIconHitTesting];
    printf("SS_GUI_SMOKE_GRID_HITTEST=%s\n", hitOk ? "PASS" : "FAIL");
    if (!hitOk)
        fails++;

    /* 6. Live external theme notification sync (Light -> Dark -> Light). */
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

    /* 7. displayScaleFactor readback returns valid 1.0 or 2.0. */
    double scale = [[SSBackend sharedBackend] displayScaleFactor];
    BOOL scaleOk = (scale == 1.0 || scale == 2.0);
    printf("SS_GUI_SMOKE_DISPLAY_SCALE=%s scale=%.1f\n", scaleOk ? "PASS" : "FAIL", scale);
    if (!scaleOk)
        fails++;

    /* 8. Privacy Posture live toggle ON -> OFF, leaving all 4 OFF. */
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

    /* 9. Rapid Light <-> Dark toggle + re-entrant dirty-bit guard. */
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
        if (self.pageScrollView == nil || [self.pageScrollView documentView] == nil) {
            rapidPanesOk = NO;
        }
    }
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

    /* 10. Immediate 4-pane idle click-to-flush with 0 suppressed repaints. */
    NSUInteger flushBefore = _presentFlushCount;
    NSArray<NSString *> *clickTargets = @[ @"displays", @"appearance", @"sound", @"network" ];
    NSArray<NSView *> *tiles = [self gridTileViews];
    NSUInteger clicksMatched = 0;
    BOOL noSuppressOnClick = YES;
    for (NSString *tid in clickTargets) {
        for (NSView *tv in tiles) {
            if ([[self paneIdentifierForTileView:tv] isEqualToString:tid]) {
                [self gridTileClicked:(SSGridTileView *)tv];
                break;
            }
        }
        if ([[self currentPaneID] isEqualToString:tid] && self.pageScrollView != nil &&
            [self.pageScrollView documentView] != nil) {
            clicksMatched++;
        }
        if ([self.window isKindOfClass:[SSMainWindow class]] &&
            ((SSMainWindow *)self.window).suppressRedundantDisplayUntil > 0.0) {
            noSuppressOnClick = NO;
        }
    }
    BOOL paneSwitchOk = (clicksMatched == clickTargets.count);
    NSUInteger flushDelta = _presentFlushCount - flushBefore;
    BOOL flushedOk = (![self.window isVisible]) || (flushDelta >= clickTargets.count);
    BOOL idleClickOk = (paneSwitchOk && flushedOk && noSuppressOnClick);
    printf(
        "SS_GUI_SMOKE_IDLE_CLICK_FLUSH=%s pane_switch=%d flushed=%d flushes=%lu unsuppressed=%d\n",
        idleClickOk ? "PASS" : "FAIL", paneSwitchOk ? 1 : 0, flushedOk ? 1 : 0,
        (unsigned long)flushDelta, noSuppressOnClick ? 1 : 0);
    if (!idleClickOk)
        fails++;

    /* 11. Back/Forward/Show-All history with fixed top-left & on-screen fit. */
    [self showAllPages];
    NSRect fGrid = [self.window frame];
    [self selectPaneByNameOrURL:@"about"];
    [self selectPaneByNameOrURL:@"appearance"];
    NSRect fAppear = [self.window frame];
    BOOL topLeftXOk = (fabs(fAppear.origin.x - fGrid.origin.x) < 0.5);
    [self navigateBack]; /* -> about */
    BOOL back1Ok = ([[self currentPaneID] isEqualToString:@"about"] &&
                    [[self.window title] isEqualToString:@"General"]);
    [self navigateForward]; /* -> appearance */
    BOOL fwdOk = ([[self currentPaneID] isEqualToString:@"appearance"]);
    [self showAllPages];
    BOOL gridOk = ([self activePaneIdentifier] == nil &&
                   fabs([self.window frame].size.height -
                        (hm_ss_grid_content_h_pt() + (fGrid.size.height - cb.size.height))) < 0.75);
    [self navigateBack]; /* -> appearance */
    BOOL backToAppearance = ([[self currentPaneID] isEqualToString:@"appearance"]);
    BOOL titleOk = YES;
    BOOL singleNameOk = YES;
    BOOL toolbarHasNoPageTitle = YES;
    for (NSView *sv in [self.toolbarView subviews]) {
        if (sv == self.searchField)
            continue;
        if ([sv isKindOfClass:[SSAlignedLabelView class]] || [sv isKindOfClass:[NSTextField class]])
            toolbarHasNoPageTitle = NO;
    }
    for (SSPaneDescriptor *p in self.allPanes) {
        [self selectPaneByNameOrURL:p.identifier];
        if (![[self.window title] isEqualToString:p.title])
            titleOk = NO;
        SSBasePaneController *ctrl = [self _controllerForPaneID:p.identifier];
        if (ctrl && SSViewTreeHasPageTitle([ctrl view], p.title)) {
            singleNameOk = NO; /* page header repeated the window title */
        }
    }
    titleOk = titleOk && singleNameOk && toolbarHasNoPageTitle;
    /* Window must stay fully on screen through a height change. */
    NSScreen *scr = [self.window screen] ?: [NSScreen mainScreen];
    NSRect vis = [scr visibleFrame];
    NSRect fNow = [self.window frame];
    BOOL onScreenOk = (NSMinX(fNow) >= NSMinX(vis) - 0.5 && NSMaxX(fNow) <= NSMaxX(vis) + 0.5 &&
                       NSMinY(fNow) >= NSMinY(vis) - 0.5 && NSMaxY(fNow) <= NSMaxY(vis) + 0.5);
    BOOL navOk =
        (topLeftXOk && back1Ok && fwdOk && gridOk && backToAppearance && titleOk && onScreenOk);
    printf("SS_GUI_SMOKE_NAV_HISTORY=%s top_left=%d back=%d forward=%d showall=%d titles=%d "
           "onscreen=%d\n",
           navOk ? "PASS" : "FAIL", topLeftXOk ? 1 : 0, back1Ok ? 1 : 0, fwdOk ? 1 : 0,
           gridOk ? 1 : 0, titleOk ? 1 : 0, onScreenOk ? 1 : 0);
    if (!navOk)
        fails++;

    /* 11b. #150 (2)/(5): maximized (zoomed) window keeps its size across
       pane selection, Show All, Back and Forward. */
    [self showAllPages];
    [self.window zoom:nil];
    BOOL zoomedNow = [self.window isZoomed];
    NSRect fZoom = [self.window frame];
    [self selectPaneByNameOrURL:@"about"];
    BOOL zPaneOk = NSEqualSizes([self.window frame].size, fZoom.size);
    [self selectPaneByNameOrURL:@"appearance"];
    BOOL zPane2Ok = NSEqualSizes([self.window frame].size, fZoom.size);
    [self navigateBack];
    BOOL zBackOk = NSEqualSizes([self.window frame].size, fZoom.size);
    [self navigateForward];
    BOOL zFwdOk = NSEqualSizes([self.window frame].size, fZoom.size);
    [self showAllPages];
    BOOL zShowAllOk = NSEqualSizes([self.window frame].size, fZoom.size);
    if ([self.window isZoomed])
        [self.window zoom:nil];
    BOOL zoomOk = (zoomedNow && zPaneOk && zPane2Ok && zBackOk && zFwdOk && zShowAllOk);
    printf("SS_GUI_SMOKE_ZOOM_PRESERVE=%s zoomed=%d pane=%d pane2=%d back=%d forward=%d "
           "showall=%d\n",
           zoomOk ? "PASS" : "FAIL", zoomedNow ? 1 : 0, zPaneOk ? 1 : 0, zPane2Ok ? 1 : 0,
           zBackOk ? 1 : 0, zFwdOk ? 1 : 0, zShowAllOk ? 1 : 0);
    if (!zoomOk)
        fails++;

    /* 12. Fresh Dark Mode cold-launch appearance sync & non-suppressed paint. */
    BOOL coldOrigDark = [SSTheme isDarkMode];
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), CFSTR("Dark"), kCFPreferencesAnyApplication,
                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [SSTheme refreshFromSystem];
    [SSTheme applyAppearanceToWindow:self.window];
    [self _presentWindowImmediately];
    BOOL darkActive = [SSTheme currentTheme].dark;
    BOOL winAppDark = ([[self.window appearance].name isEqualToString:NSAppearanceNameDarkAqua]);
    BOOL noColdSuppress = (![self.window isKindOfClass:[SSMainWindow class]] ||
                           ((SSMainWindow *)self.window).suppressRedundantDisplayUntil == 0.0);
    BOOL contentPresent = (self.gridView != nil || self.pageScrollView != nil);
    CFPreferencesSetValue(CFSTR("AppleInterfaceStyle"), coldOrigDark ? CFSTR("Dark") : NULL,
                          kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                          kCFPreferencesAnyHost);
    CFPreferencesSynchronize(kCFPreferencesAnyApplication, kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    [SSTheme refreshFromSystem];
    [SSTheme applyAppearanceToWindow:self.window];
    BOOL coldDarkOk = (darkActive && winAppDark && noColdSuppress && contentPresent);
    printf("SS_GUI_SMOKE_COLD_DARK_PAINT=%s dark=%d win_app=%d unsuppressed=%d content=%d\n",
           coldDarkOk ? "PASS" : "FAIL", darkActive ? 1 : 0, winAppDark ? 1 : 0,
           noColdSuppress ? 1 : 0, contentPresent ? 1 : 0);
    if (!coldDarkOk)
        fails++;

    /* 13. Every page fits its content: exact height, zero scrolling. */
    BOOL gridFitOk = YES;
    BOOL pageFitOk = YES;
    [self showAllPages];
    NSRect cbGrid = [[self.window contentView] bounds];
    if (fabs(cbGrid.size.height - hm_ss_grid_content_h_pt()) > 0.5)
        gridFitOk = NO;
    if (self.gridView == nil || fabs([self.gridView frame].size.height -
                                     (hm_ss_grid_content_h_pt() - HM_SS_TOOLBAR_H_PT)) > 0.5)
        gridFitOk = NO;
    NSMutableString *heightReport = [NSMutableString string];
    CGFloat minFitFrameH = hm_ss_grid_content_h_pt() + 28.0;
    for (SSPaneDescriptor *p in self.allPanes) {
        [self selectPaneByNameOrURL:p.identifier];
        SSBasePaneController *ctrl = self.paneControllers[p.identifier];
        NSUInteger tabCount = [ctrl tabCount];
        if (tabCount == 0)
            tabCount = 1; /* single-page panes measure their one section */
        for (NSUInteger t = 0; t < tabCount; t++) {
            if (tabCount > 1) {
                [ctrl selectTabIndex:t];
                [ctrl reloadData];
                [self.tabSegmentedControl setSelectedSegment:(NSInteger)t];
                NSView *paneView = [ctrl view];
                NSRect pf = paneView.frame;
                pf.size.width = [self.pageScrollView bounds].size.width;
                paneView.frame = pf;
                [self.pageScrollView setDocumentView:paneView];
                [self _fitWindowToCurrentState];
            }
            CGFloat tabStripH = (tabCount > 1) ? HM_SS_TAB_STRIP_H_PT : 0.0;
            CGFloat paneH = [ctrl view].frame.size.height;
            CGFloat want = hm_ss_page_content_h_pt(paneH, tabStripH);
            if (want + 28.0 < minFitFrameH)
                minFitFrameH = want + 28.0;
            NSRect cbp = [[self.window contentView] bounds];
            NSClipView *clip = (NSClipView *)[self.pageScrollView contentView];
            CGFloat docH = [[self.pageScrollView documentView] frame].size.height;
            CGFloat clipH = [clip bounds].size.height;
            NSScreen *fitScr = [self.window screen] ?: [NSScreen mainScreen];
            NSRect vis = [fitScr visibleFrame];
            CGFloat titleH = self.window.frame.size.height - cbp.size.height;
            if (titleH <= 0.0 || titleH > 80.0)
                titleH = 28.0;
            /* A page either fits exactly (no scroll) or — only when its content
               exceeds the work area minus the titlebar — caps so the whole frame
               stays on screen and scrolls inside. */
            BOOL overBudget = (want > vis.size.height - titleH);
            BOOL fit =
                overBudget
                    ? (fabs(cbp.size.height - MAX(120.0, floor(vis.size.height - titleH))) < 0.75)
                    : (fabs(cbp.size.height - want) < 0.75);
            BOOL noScroll = overBudget ? YES : (docH <= clipH + 0.5);
            if (!fit || !noScroll)
                pageFitOk = NO;
            [heightReport appendFormat:@"  SS_GUI_SMOKE_PAGE_HEIGHT_%@", p.identifier];
            if (tabCount > 1) {
                [heightReport appendFormat:@"_%@", [ctrl tabTitleAtIndex:t]];
            }
            [heightReport appendFormat:@"=%.0f\n", paneH];
        }
    }
    BOOL fitOk = (gridFitOk && pageFitOk);
    printf("SS_GUI_SMOKE_PAGE_FIT=%s grid=%d pages=%d\n", fitOk ? "PASS" : "FAIL",
           gridFitOk ? 1 : 0, pageFitOk ? 1 : 0);
    if (!fitOk)
        fails++;
    /* minSize must not exceed any fitted state frame (EdenOS setFrame clamps
       to minSize; a taller floor would shift the window on shorter pages). */
    NSSize msNow = [self.window minSize];
    BOOL minSizeOk =
        (msNow.width <= HM_SS_WIN_WIDTH_PT + 0.5 && msNow.height <= minFitFrameH + 0.5);
    printf("SS_GUI_SMOKE_MIN_SIZE=%s min=%.0fx%.0f min_frame=%.0f\n", minSizeOk ? "PASS" : "FAIL",
           msNow.width, msNow.height, minFitFrameH);
    if (!minSizeOk)
        fails++;
    printf("%s", heightReport.UTF8String);
    fflush(stdout);

    /* 14. Full keyboard use: arrows across bands, Return, Escape back. */
    [self showAllPages];
    BOOL kbOk = YES;
    [self.gridView clearFocus];
    [self.gridView moveFocusFromTile:nil groupOffset:0 lateral:0]; /* focus first */
    SSGridTileView *first = [self.gridView focusedTile];
    if (!first || ![first.paneIdentifier isEqualToString:@"about"])
        kbOk = NO;
    [self.gridView moveFocusFromTile:first groupOffset:0 lateral:2]; /* General -> Privacy */
    if (![[self.gridView focusedTile].paneIdentifier isEqualToString:@"privacy"])
        kbOk = NO;
    /* Down: nearest tile in the Hardware band (same x column -> Keyboard). */
    [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:1 lateral:0];
    if (![[self.gridView focusedTile].paneIdentifier isEqualToString:@"keyboard"])
        kbOk = NO;
    /* Down through Network (single tile) then System (single tile). */
    [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:1 lateral:0];
    if (![[self.gridView focusedTile].paneIdentifier isEqualToString:@"network"])
        kbOk = NO;
    [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:1 lateral:0];
    if (![[self.gridView focusedTile].paneIdentifier isEqualToString:@"users"])
        kbOk = NO;
    /* Up from System lands on the nearest Network tile. */
    [self.gridView moveFocusFromTile:[self.gridView focusedTile] groupOffset:-1 lateral:0];
    if (![[self.gridView focusedTile].paneIdentifier isEqualToString:@"network"])
        kbOk = NO;
    /* Return opens the focused page. */
    [self handleKeyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown
                                               location:NSZeroPoint
                                          modifierFlags:0
                                              timestamp:0.0
                                           windowNumber:0
                                                context:nil
                                             characters:@"\r"
                            charactersIgnoringModifiers:@"\r"
                                              isARepeat:NO
                                                keyCode:36]];
    BOOL returnOk = ([[self currentPaneID] isEqualToString:@"network"]);
    /* Escape goes back to the grid. */
    [self handleKeyDown:[NSEvent keyEventWithType:NSEventTypeKeyDown
                                               location:NSZeroPoint
                                          modifierFlags:0
                                              timestamp:0.0
                                           windowNumber:0
                                                context:nil
                                             characters:@"\x1b"
                            charactersIgnoringModifiers:@"\x1b"
                                              isARepeat:NO
                                                keyCode:53]];
    BOOL escOk = ([self activePaneIdentifier] == nil);
    /* Cmd-F focuses the search field. */
    [self focusSearchField];
    NSResponder *fr = [self.window firstResponder];
    BOOL cmdFOk = (fr != nil && (NSView *)fr != self.stateContentView &&
                   (NSView *)fr != (NSView *)self.window);
    [self.window makeFirstResponder:self.stateContentView];
    BOOL keyboardOk = (kbOk && returnOk && escOk && cmdFOk);
    printf("SS_GUI_SMOKE_KEYBOARD=%s arrows=%d return=%d escape=%d cmd_f=%d\n",
           keyboardOk ? "PASS" : "FAIL", kbOk ? 1 : 0, returnOk ? 1 : 0, escOk ? 1 : 0,
           cmdFOk ? 1 : 0);
    if (!keyboardOk)
        fails++;

    /* 15. Accessibility labels on every tile and toolbar control. */
    BOOL a11yOk = YES;
    for (SSGridTileView *tile in [self gridView].tiles) {
        if ([tile.accessibilityLabel length] == 0)
            a11yOk = NO;
    }
    if ([self.showAllButton.accessibilityLabel length] == 0 ||
        [self.backButton.accessibilityLabel length] == 0 ||
        [self.forwardButton.accessibilityLabel length] == 0) {
        a11yOk = NO;
    }
    /* The search field always names itself via its placeholder; the host
     * SDK additionally carries an accessibilityLabel category on NSView. */
    NSString *placeholder = [[self.searchField cell] placeholderString];
    BOOL searchNamed = ([placeholder length] > 0);
    if ([self.searchField respondsToSelector:NSSelectorFromString(@"accessibilityLabel")]) {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
        NSString *fieldLabel =
            [self.searchField performSelector:NSSelectorFromString(@"accessibilityLabel")];
#pragma clang diagnostic pop
        searchNamed = searchNamed && [fieldLabel length] > 0;
    }
    if (!searchNamed) {
        a11yOk = NO;
    }
    NSMenu *mainMenu = [NSApp mainMenu];
    NSMenu *viewMenu = nil;
    for (NSMenuItem *item in [mainMenu itemArray]) {
        if ([[item title] isEqualToString:@"View"]) {
            viewMenu = [item submenu];
        }
    }
    BOOL menuOk = NO;
    if (viewMenu) {
        NSUInteger pageItems = 0;
        for (NSMenuItem *item in [viewMenu itemArray]) {
            if ([item action] == @selector(pageFromMenu:))
                pageItems++;
        }
        menuOk = (pageItems == 8);
    }
    BOOL allA11yOk = (a11yOk && menuOk);
    printf("SS_GUI_SMOKE_A11Y=%s labels=%d view_menu=%d\n", allA11yOk ? "PASS" : "FAIL",
           a11yOk ? 1 : 0, menuOk ? 1 : 0);
    if (!allA11yOk)
        fails++;

    /* 16. Unfocused 1st grid-tile click in Light & Dark with 0 full-bg wipes. */
    BOOL fcOrigDark = [SSTheme isDarkMode];
    [[SSBackend sharedBackend] setDarkMode:NO];
    [self showAllPages];
    NSArray<NSView *> *fcTiles = [self gridTileViews];
    SSGridTileView *appearTile = nil;
    SSGridTileView *dispTile = nil;
    for (NSView *tv in fcTiles) {
        if ([tv isKindOfClass:[SSGridTileView class]]) {
            SSGridTileView *st = (SSGridTileView *)tv;
            if ([st.paneIdentifier isEqualToString:@"appearance"]) {
                appearTile = st;
            } else if ([st.paneIdentifier isEqualToString:@"displays"]) {
                dispTile = st;
            }
        }
    }
    BOOL firstMouseChainOk =
        ([self.stateContentView acceptsFirstMouse:nil] && [self.gridView acceptsFirstMouse:nil] &&
         appearTile != nil && [appearTile acceptsFirstMouse:nil] && dispTile != nil &&
         [dispTile acceptsFirstMouse:nil]);
    BOOL lightClickOk = NO;
    BOOL darkClickOk = NO;
    BOOL noBlankWipeOk = NO;
    NSUInteger bgWipes = 99;
    if (appearTile && dispTile && [self.window isKindOfClass:[SSMainWindow class]]) {
        SSMainWindow *mw = (SSMainWindow *)self.window;
        mw.hasPresentedInitialFrame = YES;
        NSUInteger wipesBefore = mw.fullBackgroundDisplayCount;

        /* 16a. Light mode: grid -> unfocused -> 1st click Appearance -> Displays. */
        mw.userInteracted = NO;
        mw.deferDisplayForPendingClick = NO;
        mw.needsTitlebarPresent = NO;
        [mw resignKeyWindow];
        [mw resignMainWindow];

        NSRect ab = [appearTile bounds];
        NSPoint appearWinPt = [appearTile convertPoint:NSMakePoint(NSMidX(ab), NSMidY(ab))
                                                toView:nil];
        NSEvent *firstClick = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                 location:appearWinPt
                                            modifierFlags:0
                                                timestamp:0.0
                                             windowNumber:0
                                                  context:nil
                                              eventNumber:1
                                               clickCount:1
                                                 pressure:1.0];
        NSView *firstHit =
            firstClick ? [self hitTestWindowPoint:[firstClick locationInWindow]] : nil;
        [mw becomeKeyWindow];
        [mw becomeMainWindow];
        BOOL lightDeferred = (mw.deferDisplayForPendingClick && mw.needsTitlebarPresent &&
                              (mw.deferDisplayDeadline - CFAbsoluteTimeGetCurrent()) <= 0.25);
        if (firstClick) {
            [mw sendEvent:firstClick];
        }
        if (![[self currentPaneID] isEqualToString:@"appearance"] && ![mw isVisible] &&
            firstHit == appearTile && [firstHit acceptsFirstMouse:firstClick]) {
            [firstHit mouseDown:firstClick];
        }
        BOOL lightFirstOk =
            (lightDeferred && firstHit == appearTile &&
             [[self currentPaneID] isEqualToString:@"appearance"] && self.pageScrollView != nil &&
             [self.pageScrollView documentView] != nil && !mw.deferDisplayForPendingClick &&
             !mw.needsTitlebarPresent && mw.userInteracted);

        /* Show All toolbar click (page state) returns to the grid first-clickable. */
        NSRect sb = [self.showAllButton bounds];
        NSPoint showAllWinPt = [self.showAllButton convertPoint:NSMakePoint(NSMidX(sb), NSMidY(sb))
                                                         toView:nil];
        NSEvent *showAllClick = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                   location:showAllWinPt
                                              modifierFlags:0
                                                  timestamp:0.0
                                               windowNumber:0
                                                    context:nil
                                                eventNumber:2
                                                 clickCount:1
                                                   pressure:1.0];
        NSView *showAllHit =
            showAllClick ? [self hitTestWindowPoint:[showAllClick locationInWindow]] : nil;
        BOOL showAllOk = NO;
        if (showAllClick) {
            [mw sendEvent:showAllClick];
        }
        if (![self._stateIdentifier isEqualToString:SSGridStateIdentifier] && ![mw isVisible] &&
            showAllHit == (NSView *)self.showAllButton &&
            [showAllHit acceptsFirstMouse:showAllClick]) {
            [showAllHit mouseDown:showAllClick];
        }
        showAllOk = ([self activePaneIdentifier] == nil && self.gridView != nil &&
                     [self.gridView superview] != nil);

        /* Second tile click from the re-attached grid. */
        NSRect db = [dispTile bounds];
        NSPoint dispWinPt = [dispTile convertPoint:NSMakePoint(NSMidX(db), NSMidY(db)) toView:nil];
        NSEvent *secondClick = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                  location:dispWinPt
                                             modifierFlags:0
                                                 timestamp:0.0
                                              windowNumber:0
                                                   context:nil
                                               eventNumber:3
                                                clickCount:1
                                                  pressure:1.0];
        NSView *secondHit =
            secondClick ? [self hitTestWindowPoint:[secondClick locationInWindow]] : nil;
        if (secondClick) {
            [mw sendEvent:secondClick];
            if (![[self currentPaneID] isEqualToString:@"displays"] && secondHit == dispTile &&
                [secondHit acceptsFirstMouse:secondClick]) {
                [secondHit mouseDown:secondClick];
            }
        }
        lightClickOk =
            (lightFirstOk && showAllOk && secondHit == dispTile &&
             [[self currentPaneID] isEqualToString:@"displays"] && self.pageScrollView != nil);

        /* 16b. Dark mode: page -> unfocused -> 1st grid click Appearance. */
        [[SSBackend sharedBackend] setDarkMode:YES];
        [self showAllPages];
        mw.userInteracted = NO;
        mw.deferDisplayForPendingClick = NO;
        mw.needsTitlebarPresent = NO;
        [mw resignKeyWindow];
        [mw resignMainWindow];

        NSEvent *darkClick = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                location:appearWinPt
                                           modifierFlags:0
                                               timestamp:0.0
                                            windowNumber:0
                                                 context:nil
                                             eventNumber:3
                                              clickCount:1
                                                pressure:1.0];
        NSView *darkHit = darkClick ? [self hitTestWindowPoint:[darkClick locationInWindow]] : nil;
        [mw becomeKeyWindow];
        [mw becomeMainWindow];
        BOOL darkDeferred = (mw.deferDisplayForPendingClick && mw.needsTitlebarPresent &&
                             (mw.deferDisplayDeadline - CFAbsoluteTimeGetCurrent()) <= 0.25);
        if (darkClick) {
            [mw sendEvent:darkClick];
            if (![[self currentPaneID] isEqualToString:@"appearance"] && darkHit == appearTile &&
                [darkHit acceptsFirstMouse:darkClick]) {
                [darkHit mouseDown:darkClick];
            }
        }
        darkClickOk =
            ([SSTheme currentTheme].dark && darkDeferred && darkHit == appearTile &&
             [[self currentPaneID] isEqualToString:@"appearance"] && self.pageScrollView != nil &&
             !mw.deferDisplayForPendingClick && !mw.needsTitlebarPresent && mw.userInteracted);

        bgWipes = mw.fullBackgroundDisplayCount - wipesBefore;
        noBlankWipeOk = (bgWipes == 0);
    }
    [[SSBackend sharedBackend] setDarkMode:fcOrigDark];
    BOOL firstClickOk = (firstMouseChainOk && lightClickOk && darkClickOk && noBlankWipeOk);
    printf("SS_GUI_SMOKE_FIRST_CLICK=%s first_mouse=%d light_click=%d dark_click=%d "
           "no_blank_wipe=%d wipes=%lu\n",
           firstClickOk ? "PASS" : "FAIL", firstMouseChainOk ? 1 : 0, lightClickOk ? 1 : 0,
           darkClickOk ? 1 : 0, noBlankWipeOk ? 1 : 0, (unsigned long)bgWipes);
    if (!firstClickOk)
        fails++;

    /* 17. Issue #100: key/value rows share one centre line: the row builder
     * must draw both the key and the value with the same centred label view
     * and identical frame geometry (a NSTextField key draws its text about
     * 2-3 pt above the row centre on EdenOS AppKit). Host AppKit also lets
     * us render a sample row offscreen and compare the ink centres. */
    {
        BOOL rowCenterOk = NO;
        BOOL rowViewsOk = NO;
        CGFloat rowDelta = -1.0;
        const CGFloat rowW = 500.0, rowH = 40.0, sc = 2.0;
        SSFlippedView *card = [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, rowW, rowH)];
        card.fillColor = [NSColor colorWithCalibratedRed:1.0 green:0.0 blue:1.0 alpha:1.0];
        card.borderColor = nil;
        card.cornerRadius = 0.0;
        card.borderWidth = 0.0;
        SSAddKeyValueRow(card, 0, rowW, @"Model", @"Model", NO);
        NSArray<NSView *> *rowSubs = [card subviews];
        if (rowSubs.count == 2) {
            NSView *k = rowSubs[0], *v = rowSubs[1];
            rowViewsOk = ([k isKindOfClass:[SSAlignedLabelView class]] &&
                          [v isKindOfClass:[SSAlignedLabelView class]] &&
                          fabs(NSMidY([k frame]) - NSMidY([v frame])) < 0.01 &&
                          fabs([k frame].size.height - [v frame].size.height) < 0.01);
        }
        NSInteger pw = (NSInteger)(rowW * sc), ph = (NSInteger)(rowH * sc);
        NSBitmapImageRep *rep =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:pw
                                                    pixelsHigh:ph
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSDeviceRGBColorSpace
                                                  bitmapFormat:0
                                                   bytesPerRow:0
                                                  bitsPerPixel:0];
        if (rep) {
            [rep setSize:NSMakeSize(rowW, rowH)];
        }
        NSGraphicsContext *gctx =
            rep ? [NSGraphicsContext graphicsContextWithBitmapImageRep:rep] : nil;
        if (gctx) {
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext:gctx];
            [card displayRectIgnoringOpacity:NSMakeRect(0, 0, rowW, rowH) inContext:gctx];
            [NSGraphicsContext restoreGraphicsState];
            const unsigned char *base = [rep bitmapData];
            NSInteger bpr = [rep bytesPerRow];
            if (base && bpr >= pw * 4) {
                unsigned char bg[3] = {base[0], base[1], base[2]};
                BOOL lf = NO, vf = NO;
                CGFloat lc = SSRowInkCenterY(base, bpr, (NSInteger)(16 * sc), (NSInteger)(186 * sc),
                                             ph, bg, &lf);
                CGFloat vc = SSRowInkCenterY(base, bpr, (NSInteger)(190 * sc),
                                             (NSInteger)((rowW - 16) * sc), ph, bg, &vf);
                if (lf && vf) {
                    rowDelta = fabs(lc - vc) / sc;
                    rowCenterOk = (rowDelta <= 1.0);
                    printf("SS_GUI_SMOKE_ROW_CENTER_SAMPLE label_y=%.2f value_y=%.2f scale=%.1f\n",
                           (double)(lc / sc), (double)(vc / sc), (double)sc);
                }
            }
        }
        rowCenterOk = rowCenterOk && rowViewsOk;
        printf("SS_GUI_SMOKE_ROW_CENTER=%s delta_pt=%.2f same_view=%d\n",
               rowCenterOk ? "PASS" : "FAIL", (double)rowDelta, rowViewsOk ? 1 : 0);
        if (!rowCenterOk)
            fails++;
    }

    /* 18. Two-row continuous header: native titlebar row 1 (lights + centred
       title), toolbar row 2 (joined Back/Forward, Show All text, Search right),
       no page title in toolbar, seam cover over the native rule. */
    [self showAllPages];
    NSRect headerCb = [[self.window contentView] bounds];
    NSRect headerFrame = [self.window frame];
    CGFloat titlebarRowH = headerFrame.size.height - headerCb.size.height;
    NSRect backF = [self.backButton frame];
    NSRect fwdF = [self.forwardButton frame];
    NSRect showF = [self.showAllButton frame];
    NSRect searchF = [self.searchField frame];
    BOOL twoRows =
        (titlebarRowH >= 20.0 && titlebarRowH <= 36.0 &&
         fabs(NSHeight([self.toolbarView frame]) - HM_SS_TOOLBAR_H_PT) < 0.5 &&
         fabs(NSMinY([self.toolbarView frame]) - NSMinY([self.contentRoot bounds])) < 0.5);
    BOOL joined =
        (fabs(NSMaxX(backF) - NSMinX(fwdF)) < 0.5 &&
         fabs(NSWidth(backF) - HM_SS_NAV_BTN_PT) < 0.5 &&
         fabs(NSHeight(backF) - NSHeight(fwdF)) < 0.5 && fabs(NSMinY(backF) - NSMinY(fwdF)) < 0.5);
    BOOL showAllOk = ([self.showAllButton.accessibilityLabel isEqualToString:@"Show All"] &&
                      fabs(NSWidth(showF) - HM_SS_SHOW_ALL_W_PT) < 0.5 &&
                      fabs(NSMinX(showF) - (NSMaxX(fwdF) + HM_SS_NAV_GAP_PT)) < 0.5);
    BOOL searchRightOk = (fabs(NSMaxX(searchF) - (NSWidth(headerCb) - HM_SS_CONTENT_X_PT)) < 0.5 &&
                          NSMinX(searchF) > NSMaxX(showF));
    BOOL noToolbarTitle = YES;
    for (NSView *sv in [self.toolbarView subviews]) {
        if (sv == self.searchField)
            continue;
        if ([sv isKindOfClass:[SSAlignedLabelView class]] || [sv isKindOfClass:[NSTextField class]])
            noToolbarTitle = NO;
    }
    NSView *headerContentView = [self.window contentView];
    NSView *headerFrameView = [headerContentView superview];
    NSRect seamF = [self.titlebarSeamView frame];
    BOOL seamOk =
        (self.titlebarSeamView != nil && self.titlebarSeamView.superview == headerFrameView &&
         fabs(NSWidth(seamF) - NSWidth([headerFrameView bounds])) < 0.5 &&
         fabs(NSMinY(seamF) - NSMaxY([headerContentView frame])) < 0.5 &&
         fabs(NSHeight(seamF) - 1.0) < 0.5);
    BOOL headerOk = (twoRows && joined && showAllOk && searchRightOk && noToolbarTitle && seamOk);
    printf("SS_GUI_SMOKE_HEADER=%s rows=2 joined=%d showall=1 search=1 no_title=%d seam=%d\n",
           headerOk ? "PASS" : "FAIL", joined ? 1 : 0, noToolbarTitle ? 1 : 0, seamOk ? 1 : 0);
    if (!headerOk)
        fails++;

    /* 19. One UI font throughout (weighted and plain factories agree). */
    NSFont *uiReg = SSUIFont(13.0, NSFontWeightRegular);
    NSFont *uiSemi = SSUIFont(13.0, NSFontWeightSemibold);
    NSFont *plainFont = [NSFont systemFontOfSize:13.0];
    NSFont *weightedFont = [NSFont systemFontOfSize:13.0 weight:NSFontWeightSemibold];
    NSString *famReg = [uiReg familyName] ?: @"";
    NSString *famSemi = [uiSemi familyName] ?: @"";
    NSString *famPlain = [plainFont familyName] ?: @"";
    NSString *famWeighted = [weightedFont familyName] ?: @"";
    BOOL uiFontOk = (uiReg != nil && uiSemi != nil && plainFont != nil && weightedFont != nil &&
                     [famReg isEqualToString:famSemi] && [famReg isEqualToString:famPlain] &&
                     [famReg isEqualToString:famWeighted] && ![famReg hasPrefix:@"Liberation"] &&
                     ![famReg hasPrefix:@"Helvetica"]);
    printf("SS_GUI_SMOKE_UI_FONT=%s family=%s\n", uiFontOk ? "PASS" : "FAIL", famReg.UTF8String);
    if (!uiFontOk)
        fails++;

    /* 20. #150 control audit: privileged Users controls are disabled and
       explained when Settings is not root; root keeps them enabled. */
    [self selectPaneByNameOrURL:@"users"];
    SSUsersPaneController *usersCtrl =
        (SSUsersPaneController *)self.paneControllers[@"users"];
    NSButton *pwButton = nil;
    NSSwitch *autoSwitch = nil;
    NSUInteger adminCaptions = 0;
    if (usersCtrl)
        SSInspectUsersControls([usersCtrl view], &pwButton, &autoSwitch, &adminCaptions);
    BOOL isRoot = (geteuid() == 0);
    BOOL buttonStateOk = (pwButton != nil && [pwButton isEnabled] == isRoot);
    BOOL switchStateOk = (autoSwitch != nil && [autoSwitch isEnabled] == isRoot);
    BOOL captionsOk = (isRoot || adminCaptions >= 2);
    BOOL switchGuardOk = YES;
    if (!isRoot && autoSwitch) {
        NSInteger beforeState = [autoSwitch state];
        [autoSwitch performClick:nil];
        switchGuardOk = ([autoSwitch state] == beforeState);
    }
    BOOL controlsAuditOk =
        (buttonStateOk && switchStateOk && captionsOk && switchGuardOk);
    printf("SS_GUI_SMOKE_CONTROLS_AUDIT=%s root=%d button_state=%d switch_state=%d "
           "captions=%lu guard=%d\n",
           controlsAuditOk ? "PASS" : "FAIL", isRoot ? 1 : 0, buttonStateOk ? 1 : 0,
           switchStateOk ? 1 : 0, (unsigned long)adminCaptions, switchGuardOk ? 1 : 0);
    if (!controlsAuditOk)
        fails++;

    printf("SS_GUI_SMOKE_RESULT=%s FAILS=%d\n", (fails == 0) ? "PASS" : "FAIL", fails);
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

@end
