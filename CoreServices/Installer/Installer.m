/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Installer.m — macOS-Grade /System/Library/CoreServices/Installer.app for EdenOS.
 *
 * 4-Step Wizard UI (620x440):
 *   1. Introduction — title, identifier, version, install size, welcome/readme summary
 *   2. Destination  — mounted volumes (/ and /Volumes subdirs via statvfs) & install path
 *   3. Installation — live NSProgressIndicator + status label (expand, preinstall,
 *                     atomic payload install, postinstall, receipts, LSRegisterURL)
 *   4. Summary      — installed file count, target path, receipts, and Open App button
 *
 * CLI Mode:
 *   Installer --inspect <path.pkg>
 *   Installer --install <path.pkg> [--target <dir>]
 *   Installer <path.pkg>              (GUI mode; matches DiskImageMounter handoff)
 */

#import <Cocoa/Cocoa.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreServices/CoreServices.h>

#import "pkg_engine.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern OSStatus LSOpenCFURLRef(CFURLRef inURL, CFURLRef *outLaunchedURL);

typedef enum {
    WIZARD_STEP_INTRO = 0,
    WIZARD_STEP_DEST  = 1,
    WIZARD_STEP_INST  = 2,
    WIZARD_STEP_DONE  = 3
} WizardStep;

/* -------------------------------------------------------------------------- */
/* UI Helpers & Custom Views                                                  */
/* -------------------------------------------------------------------------- */

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat fontSize, BOOL bold, NSTextAlignment align) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:frame];
    [tf setStringValue:text ?: @""];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setAlignment:align];
    [tf setFont:(bold ? [NSFont boldSystemFontOfSize:fontSize] : [NSFont systemFontOfSize:fontSize])];
    return [tf autorelease];
}

@interface InstallerSidebarView : NSView
@end

@implementation InstallerSidebarView
- (void)drawRect:(NSRect)dirtyRect {
    [super drawRect:dirtyRect];
    NSRect b = [self bounds];
    [[NSColor colorWithCalibratedRed:0.93 green:0.94 blue:0.96 alpha:1.0] setFill];
    NSRectFill(b);
    [[NSColor colorWithCalibratedRed:0.82 green:0.84 blue:0.87 alpha:1.0] setFill];
    NSRectFill(NSMakeRect(b.size.width - 1.0, 0, 1.0, b.size.height));
}
@end

@interface InstallerFooterBar : NSView
@end

@implementation InstallerFooterBar
- (void)drawRect:(NSRect)dirtyRect {
    [super drawRect:dirtyRect];
    NSRect b = [self bounds];
    [[NSColor colorWithCalibratedRed:0.96 green:0.96 blue:0.97 alpha:1.0] setFill];
    NSRectFill(b);
    [[NSColor colorWithCalibratedRed:0.84 green:0.85 blue:0.88 alpha:1.0] setFill];
    NSRectFill(NSMakeRect(0, b.size.height - 1.0, b.size.width, 1.0));
}
@end

/* -------------------------------------------------------------------------- */
/* Main Wizard Controller & NSApplicationDelegate                             */
/* -------------------------------------------------------------------------- */

@interface InstallerController : NSObject <NSApplicationDelegate, NSWindowDelegate> {
    NSString *_pendingPkgPath;
    PkgPackage *_pkg;
    NSArray *_volumes;
    NSInteger _selectedVolumeIndex;
    PkgInstallResult *_installResult;
    WizardStep _step;
    BOOL _installing;
    double _smokeExitSeconds;
    BOOL _autoInstall;
    int _guiExitCode;

    NSWindow *_window;
    InstallerSidebarView *_sidebar;
    NSView *_contentHost;
    InstallerFooterBar *_footerBar;

    NSTextField *_stepMarkers[4];
    NSTextField *_stepLabels[4];
    NSView *_stepViews[4];

    /* Step 1: Intro */
    NSTextField *_introTitle;
    NSTextField *_introMeta;
    NSTextField *_introWelcome;

    /* Step 2: Destination */
    NSView *_volumeListHost;
    NSMutableArray *_volumeButtons;
    NSTextField *_destResolvedLabel;

    /* Step 3: Installation */
    NSTextField *_instHeadline;
    NSProgressIndicator *_progressBar;
    NSTextField *_instStatusLabel;

    /* Step 4: Summary */
    NSTextField *_summaryBadge;
    NSTextField *_summaryHeadline;
    NSTextField *_summaryDetail;

    /* Footer Buttons */
    NSButton *_backButton;
    NSButton *_primaryButton;
    NSButton *_openAppButton;
    NSButton *_closeButton;
}
- (void)setInitialPackagePath:(NSString *)path;
- (void)setSmokeExitSeconds:(double)secs;
- (void)setAutoInstall:(BOOL)autoInstall;
- (int)guiExitCode;
@end

@implementation InstallerController

- (instancetype)init {
    self = [super init];
    if (self) {
        _volumeButtons = [[NSMutableArray alloc] init];
        _selectedVolumeIndex = 0;
        _step = WIZARD_STEP_INTRO;
    }
    return self;
}

- (void)dealloc {
    [_pendingPkgPath release];
    [_pkg release];
    [_volumes release];
    [_installResult release];
    [_volumeButtons release];
    [_window release];
    [super dealloc];
}

- (void)setInitialPackagePath:(NSString *)path {
    [_pendingPkgPath release];
    _pendingPkgPath = [path copy];
}

- (void)setSmokeExitSeconds:(double)secs {
    _smokeExitSeconds = secs;
}

- (void)setAutoInstall:(BOOL)autoInstall {
    _autoInstall = autoInstall;
}

- (int)guiExitCode {
    return _guiExitCode;
}

- (NSString *)selectedVolumePath {
    if (_volumes && _selectedVolumeIndex >= 0 && (NSUInteger)_selectedVolumeIndex < [_volumes count]) {
        PkgVolumeInfo *v = [_volumes objectAtIndex:(NSUInteger)_selectedVolumeIndex];
        return v->_mountPath ?: @"/";
    }
    return @"/";
}

- (void)refreshSidebar {
    for (int i = 0; i < 4; i++) {
        if (i < (int)_step) {
            [_stepMarkers[i] setStringValue:@"✓"];
            [_stepMarkers[i] setTextColor:[NSColor colorWithCalibratedRed:0.12 green:0.56 blue:0.25 alpha:1.0]];
            [_stepLabels[i] setFont:[NSFont systemFontOfSize:13.0]];
            [_stepLabels[i] setTextColor:[NSColor labelColor]];
        } else if (i == (int)_step) {
            [_stepMarkers[i] setStringValue:@"●"];
            [_stepMarkers[i] setTextColor:[NSColor colorWithCalibratedRed:0.10 green:0.45 blue:0.92 alpha:1.0]];
            [_stepLabels[i] setFont:[NSFont boldSystemFontOfSize:13.0]];
            [_stepLabels[i] setTextColor:[NSColor labelColor]];
        } else {
            [_stepMarkers[i] setStringValue:@"○"];
            [_stepMarkers[i] setTextColor:[NSColor secondaryLabelColor]];
            [_stepLabels[i] setFont:[NSFont systemFontOfSize:13.0]];
            [_stepLabels[i] setTextColor:[NSColor secondaryLabelColor]];
        }
    }
}

- (void)refreshButtonsAndStepView {
    for (int i = 0; i < 4; i++) {
        [_stepViews[i] setHidden:(i != (int)_step)];
    }
    [self refreshSidebar];

    if (_step == WIZARD_STEP_INTRO) {
        [_backButton setHidden:YES];
        [_openAppButton setHidden:YES];
        [_closeButton setHidden:NO];
        [_closeButton setTitle:@"Close"];
        [_primaryButton setHidden:NO];
        [_primaryButton setTitle:@"Continue"];
        [_primaryButton setEnabled:(_pkg != nil)];
    } else if (_step == WIZARD_STEP_DEST) {
        [_backButton setHidden:NO];
        [_backButton setEnabled:YES];
        [_openAppButton setHidden:YES];
        [_closeButton setHidden:YES];
        [_primaryButton setHidden:NO];
        [_primaryButton setTitle:@"Install"];
        [_primaryButton setEnabled:(_pkg != nil)];
    } else if (_step == WIZARD_STEP_INST) {
        [_backButton setHidden:NO];
        [_backButton setEnabled:NO];
        [_openAppButton setHidden:YES];
        [_closeButton setHidden:YES];
        [_primaryButton setHidden:NO];
        [_primaryButton setTitle:@"Installing..."];
        [_primaryButton setEnabled:NO];
    } else {
        [_backButton setHidden:YES];
        [_primaryButton setHidden:YES];
        [_closeButton setHidden:NO];
        [_closeButton setTitle:@"Close"];
        BOOL hasApp = (_installResult && _installResult->_success &&
                       [_installResult->_installedAppPaths count] > 0);
        [_openAppButton setHidden:!hasApp];
        [_openAppButton setEnabled:hasApp];
    }
}

- (void)updateDestinationLabel {
    NSString *vol = [self selectedVolumePath];
    NSString *loc = _pkg ? [_pkg primaryInstallLocation] : @"/";
    NSString *resolved = PkgResolveTargetDir(vol, loc);
    [_destResolvedLabel setStringValue:[NSString stringWithFormat:@"Install location: %@", resolved]];
}

- (void)selectVolumeAction:(id)sender {
    NSInteger tag = [(NSButton *)sender tag];
    _selectedVolumeIndex = tag;
    for (NSUInteger i = 0; i < [_volumeButtons count]; i++) {
        NSButton *btn = [_volumeButtons objectAtIndex:i];
        [btn setState:((NSInteger)i == tag) ? NSControlStateValueOn : NSControlStateValueOff];
    }
    [self updateDestinationLabel];
}

- (void)populateVolumes {
    for (NSView *sv in [[_volumeListHost subviews] copy]) {
        [sv removeFromSuperview];
    }
    [_volumeButtons removeAllObjects];

    [_volumes release];
    _volumes = [PkgEnumerateVolumes() retain];
    _selectedVolumeIndex = 0;

    CGFloat y = 164.0;
    for (NSUInteger i = 0; i < [_volumes count] && y >= 10.0; i++) {
        PkgVolumeInfo *v = [_volumes objectAtIndex:i];
        NSString *label = [NSString stringWithFormat:@"%@ (%@) — %@ available",
                           v->_name, v->_mountPath, PkgFormatBytes(v->_freeBytes)];
        NSButton *btn = [[[NSButton alloc] initWithFrame:NSMakeRect(4, y, 400, 26)] autorelease];
        [btn setButtonType:NSButtonTypeRadio];
        [btn setTitle:label];
        [btn setTag:(NSInteger)i];
        [btn setState:(i == 0) ? NSControlStateValueOn : NSControlStateValueOff];
        [btn setTarget:self];
        [btn setAction:@selector(selectVolumeAction:)];
        [_volumeListHost addSubview:btn];
        [_volumeButtons addObject:btn];
        y -= 32.0;
    }
    [self updateDestinationLabel];
}

- (void)buildWindow {
    NSRect frame = NSMakeRect(200, 180, 620, 440);
    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
    _window = [[NSWindow alloc] initWithContentRect:frame
                                          styleMask:style
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:_pkg ? [NSString stringWithFormat:@"Install %@", _pkg->_title] : @"Installer"];
    [_window setDelegate:self];

    NSView *root = [_window contentView];

    /* Left Step-Tracker Sidebar (170x384 above footer) */
    _sidebar = [[[InstallerSidebarView alloc] initWithFrame:NSMakeRect(0, 56, 170, 384)] autorelease];
    NSTextField *sideTitle = make_label(NSMakeRect(18, 336, 134, 24), @"Install", 15.0, YES, NSTextAlignmentLeft);
    [_sidebar addSubview:sideTitle];

    NSArray *stepNames = @[@"Introduction", @"Destination", @"Installation", @"Summary"];
    CGFloat sy = 290.0;
    for (int i = 0; i < 4; i++) {
        _stepMarkers[i] = make_label(NSMakeRect(18, sy, 18, 20), @"○", 13.0, YES, NSTextAlignmentCenter);
        _stepLabels[i] = make_label(NSMakeRect(40, sy, 120, 20), [stepNames objectAtIndex:(NSUInteger)i], 13.0, NO, NSTextAlignmentLeft);
        [_sidebar addSubview:_stepMarkers[i]];
        [_sidebar addSubview:_stepLabels[i]];
        sy -= 34.0;
    }
    [root addSubview:_sidebar];

    /* Right Content Host (450x384) */
    _contentHost = [[[NSView alloc] initWithFrame:NSMakeRect(170, 56, 450, 384)] autorelease];
    [root addSubview:_contentHost];

    /* --- Step 1: Introduction --- */
    NSView *vIntro = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 450, 384)] autorelease];
    _introTitle = make_label(NSMakeRect(24, 332, 402, 28), @"Welcome to Installer", 18.0, YES, NSTextAlignmentLeft);
    _introMeta = make_label(NSMakeRect(24, 290, 402, 36), @"", 12.0, NO, NSTextAlignmentLeft);
    [_introMeta setTextColor:[NSColor secondaryLabelColor]];
    _introWelcome = make_label(NSMakeRect(24, 36, 402, 240), @"Select a .pkg or .mpkg installer package to begin.", 12.5, NO, NSTextAlignmentLeft);
    [vIntro addSubview:_introTitle];
    [vIntro addSubview:_introMeta];
    [vIntro addSubview:_introWelcome];
    _stepViews[0] = vIntro;
    [_contentHost addSubview:vIntro];

    /* --- Step 2: Destination --- */
    NSView *vDest = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 450, 384)] autorelease];
    NSTextField *destTitle = make_label(NSMakeRect(24, 332, 402, 28), @"Select a Destination", 18.0, YES, NSTextAlignmentLeft);
    NSTextField *destSub = make_label(NSMakeRect(24, 304, 402, 20), @"Select the disk where you want to install this software.", 12.5, NO, NSTextAlignmentLeft);
    [destSub setTextColor:[NSColor secondaryLabelColor]];
    _volumeListHost = [[[NSView alloc] initWithFrame:NSMakeRect(24, 96, 402, 196)] autorelease];
    _destResolvedLabel = make_label(NSMakeRect(24, 42, 402, 24), @"Install location: /", 12.5, YES, NSTextAlignmentLeft);
    [vDest addSubview:destTitle];
    [vDest addSubview:destSub];
    [vDest addSubview:_volumeListHost];
    [vDest addSubview:_destResolvedLabel];
    _stepViews[1] = vDest;
    [_contentHost addSubview:vDest];

    /* --- Step 3: Installation --- */
    NSView *vInst = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 450, 384)] autorelease];
    _instHeadline = make_label(NSMakeRect(24, 332, 402, 28), @"Installing Software", 18.0, YES, NSTextAlignmentLeft);
    _progressBar = [[[NSProgressIndicator alloc] initWithFrame:NSMakeRect(24, 210, 402, 20)] autorelease];
    [_progressBar setIndeterminate:NO];
    [_progressBar setMinValue:0.0];
    [_progressBar setMaxValue:100.0];
    [_progressBar setDoubleValue:0.0];
    _instStatusLabel = make_label(NSMakeRect(24, 178, 402, 24), @"Preparing...", 12.5, NO, NSTextAlignmentLeft);
    [_instStatusLabel setTextColor:[NSColor secondaryLabelColor]];
    [vInst addSubview:_instHeadline];
    [vInst addSubview:_progressBar];
    [vInst addSubview:_instStatusLabel];
    _stepViews[2] = vInst;
    [_contentHost addSubview:vInst];

    /* --- Step 4: Summary --- */
    NSView *vDone = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 450, 384)] autorelease];
    _summaryBadge = make_label(NSMakeRect(24, 300, 48, 48), @"✓", 36.0, YES, NSTextAlignmentCenter);
    _summaryHeadline = make_label(NSMakeRect(76, 312, 350, 28), @"The installation was successful.", 17.0, YES, NSTextAlignmentLeft);
    _summaryDetail = make_label(NSMakeRect(24, 60, 402, 224), @"", 12.5, NO, NSTextAlignmentLeft);
    [vDone addSubview:_summaryBadge];
    [vDone addSubview:_summaryHeadline];
    [vDone addSubview:_summaryDetail];
    _stepViews[3] = vDone;
    [_contentHost addSubview:vDone];

    /* Bottom Footer Bar (620x56) */
    _footerBar = [[[InstallerFooterBar alloc] initWithFrame:NSMakeRect(0, 0, 620, 56)] autorelease];

    _backButton = [[[NSButton alloc] initWithFrame:NSMakeRect(396, 12, 96, 32)] autorelease];
    [_backButton setTitle:@"Go Back"];
    [_backButton setBezelStyle:NSBezelStyleRounded];
    [_backButton setTarget:self];
    [_backButton setAction:@selector(goBackAction:)];
    [_footerBar addSubview:_backButton];

    _openAppButton = [[[NSButton alloc] initWithFrame:NSMakeRect(386, 12, 106, 32)] autorelease];
    [_openAppButton setTitle:@"Open App"];
    [_openAppButton setBezelStyle:NSBezelStyleRounded];
    [_openAppButton setTarget:self];
    [_openAppButton setAction:@selector(openInstalledAppAction:)];
    [_footerBar addSubview:_openAppButton];

    _closeButton = [[[NSButton alloc] initWithFrame:NSMakeRect(18, 12, 92, 32)] autorelease];
    [_closeButton setTitle:@"Close"];
    [_closeButton setBezelStyle:NSBezelStyleRounded];
    [_closeButton setTarget:self];
    [_closeButton setAction:@selector(closeAction:)];
    [_footerBar addSubview:_closeButton];

    _primaryButton = [[[NSButton alloc] initWithFrame:NSMakeRect(500, 12, 102, 32)] autorelease];
    [_primaryButton setTitle:@"Continue"];
    [_primaryButton setBezelStyle:NSBezelStyleRounded];
    [_primaryButton setKeyEquivalent:@"\r"];
    [_primaryButton setTarget:self];
    [_primaryButton setAction:@selector(primaryAction:)];
    [_footerBar addSubview:_primaryButton];

    [root addSubview:_footerBar];

    [self populateVolumes];
    [self refreshButtonsAndStepView];
    [_window makeKeyAndOrderFront:nil];
}

- (void)loadPackageAtPath:(NSString *)path {
    [_pkg release];
    _pkg = nil;
    NSString *err = nil;
    PkgPackage *loaded = PkgInspectPackage(path, &err);
    if (loaded) {
        _pkg = [loaded retain];
    }

    if (!_window) {
        [self buildWindow];
    }

    if (_pkg) {
        [_window setTitle:[NSString stringWithFormat:@"Install %@", _pkg->_title]];
        [_introTitle setStringValue:[NSString stringWithFormat:@"Welcome to the %@ Installer", _pkg->_title]];
        NSString *kind = _pkg->_isDistribution ? @"Distribution Package" : @"Component Package";
        [_introMeta setStringValue:[NSString stringWithFormat:
                                    @"%@  •  %@  •  v%@  •  %@",
                                    kind,
                                    [_pkg primaryIdentifier],
                                    [_pkg primaryVersion],
                                    PkgFormatBytes(_pkg->_totalInstallKBytes * 1024ULL)]];
        [_introWelcome setStringValue:_pkg->_welcomeText ?: @""];
        [self updateDestinationLabel];
    } else {
        [_window setTitle:@"Installer"];
        [_introTitle setStringValue:@"Unable to Open Package"];
        [_introMeta setStringValue:path ?: @""];
        [_introWelcome setStringValue:err ?: @"The installer package could not be opened."];
    }

    _step = WIZARD_STEP_INTRO;
    [self refreshButtonsAndStepView];
}

- (void)goBackAction:(id)sender {
    (void)sender;
    if (_step == WIZARD_STEP_DEST) {
        _step = WIZARD_STEP_INTRO;
        [self refreshButtonsAndStepView];
    }
}

- (void)beginInstallation {
    if (_installing || !_pkg) return;
    _installing = YES;
    _step = WIZARD_STEP_INST;
    [_instHeadline setStringValue:[NSString stringWithFormat:@"Installing %@...", _pkg->_title]];
    [_progressBar setDoubleValue:0.0];
    [_instStatusLabel setStringValue:@"Preparing installation..."];
    [self refreshButtonsAndStepView];

    NSString *vol = [[self selectedVolumePath] copy];
    PkgPackage *pkgRef = [_pkg retain];

    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        PkgInstallResult *res = PkgPerformInstall(pkgRef, vol, NO, ^(double pct, NSString *statusText) {
            NSString *msgCopy = [statusText copy];
            dispatch_async(dispatch_get_main_queue(), ^{
                [_progressBar setDoubleValue:pct];
                [_instStatusLabel setStringValue:msgCopy ?: @""];
                [msgCopy release];
            });
        });
        [res retain];
        dispatch_async(dispatch_get_main_queue(), ^{
            _installing = NO;
            [_installResult release];
            _installResult = res;
            _step = WIZARD_STEP_DONE;

            if (res->_success) {
                [_summaryBadge setStringValue:@"✓"];
                [_summaryBadge setTextColor:[NSColor colorWithCalibratedRed:0.12 green:0.56 blue:0.25 alpha:1.0]];
                [_summaryHeadline setStringValue:@"The installation was successful."];
                NSString *appLine = ([res->_installedAppPaths count] > 0)
                    ? [NSString stringWithFormat:@"\nInstalled Application: %@", [res->_installedAppPaths objectAtIndex:0]]
                    : @"";
                NSString *rcptLine = ([res->_receiptPaths count] > 0)
                    ? [NSString stringWithFormat:@"\nReceipt: %@", [res->_receiptPaths objectAtIndex:0]]
                    : @"";
                [_summaryDetail setStringValue:[NSString stringWithFormat:
                                                @"The software was installed.\n\n"
                                                @"Installed Files: %lu\n"
                                                @"Target Path: %@%@%@",
                                                (unsigned long)res->_installedFileCount,
                                                res->_primaryInstallPath ?: @"/",
                                                appLine,
                                                rcptLine]];
            } else {
                [_summaryBadge setStringValue:@"✕"];
                [_summaryBadge setTextColor:[NSColor colorWithCalibratedRed:0.80 green:0.16 blue:0.16 alpha:1.0]];
                [_summaryHeadline setStringValue:@"The installation failed."];
                [_summaryDetail setStringValue:res->_errorMessage ?: @"An unknown error occurred during installation."];
            }

            /* Reposition Close button to bottom-right on Summary step */
            [_closeButton setFrame:NSMakeRect(500, 12, 102, 32)];
            [self refreshButtonsAndStepView];
            if (_autoInstall) {
                for (NSUInteger i = 0; i < [res->_receiptPaths count]; i++) {
                    printf("PKG_RECEIPT path=%s\n", [[res->_receiptPaths objectAtIndex:i] UTF8String]);
                }
                for (NSUInteger i = 0; i < [res->_installedAppPaths count]; i++) {
                    NSString *ap = [res->_installedAppPaths objectAtIndex:i];
                    int st = (i < [res->_lsRegisterStatuses count])
                        ? [[res->_lsRegisterStatuses objectAtIndex:i] intValue]
                        : -1;
                    printf("PKG_LS_REGISTER path=%s status=%d\n", [ap UTF8String], st);
                }
                printf("PKG_GUI_INSTALL_OK title=%s id=%s files=%lu apps=%lu receipts=%lu success=%d\n",
                       _pkg && _pkg->_title ? [_pkg->_title UTF8String] : "none",
                       _pkg ? [[_pkg primaryIdentifier] UTF8String] : "none",
                       (unsigned long)res->_installedFileCount,
                       (unsigned long)[res->_installedAppPaths count],
                       (unsigned long)[res->_receiptPaths count],
                       res->_success ? 1 : 0);
                fflush(stdout); fflush(stderr);
                _guiExitCode = res->_success ? 0 : 1;
                if (_pkg) [_pkg cleanupStaging];
                exit(_guiExitCode);
            }
        });
        [pkgRef release];
        [vol release];
    });
}

- (void)primaryAction:(id)sender {
    (void)sender;
    if (_step == WIZARD_STEP_INTRO) {
        _step = WIZARD_STEP_DEST;
        [self populateVolumes];
        [self refreshButtonsAndStepView];
    } else if (_step == WIZARD_STEP_DEST) {
        [self beginInstallation];
    }
}

- (void)openInstalledAppAction:(id)sender {
    (void)sender;
    if (!_installResult || [_installResult->_installedAppPaths count] == 0) return;
    NSString *appPath = [_installResult->_installedAppPaths objectAtIndex:0];
    const char *ap = [appPath UTF8String];
    if (!ap) return;
    CFURLRef u = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)ap, (CFIndex)strlen(ap), true);
    if (u) {
        LSOpenCFURLRef(u, NULL);
        CFRelease(u);
    }
}

- (void)closeAction:(id)sender {
    (void)sender;
    if (_pkg) [_pkg cleanupStaging];
    [NSApp terminate:nil];
}

- (void)smokeExitTimerFired:(NSTimer *)timer {
    (void)timer;
    NSRect f = (_window && [_window contentView]) ? [[_window contentView] bounds] : NSZeroRect;
    printf("PKG_GUI_SMOKE_OK title=%s id=%s window=%dx%d\n",
           _pkg && _pkg->_title ? [_pkg->_title UTF8String] : "none",
           _pkg ? [[_pkg primaryIdentifier] UTF8String] : "none",
           (int)f.size.width, (int)f.size.height);
    fflush(stdout);
    if (_pkg) [_pkg cleanupStaging];
    [NSApp terminate:nil];
}

- (void)autoStepDestFired:(NSTimer *)timer {
    (void)timer;
    if (!_pkg) {
        fprintf(stderr, "PKG_GUI_INSTALL_ERROR: package failed to load\n");
        _guiExitCode = 1;
        fflush(stdout); fflush(stderr);
        exit(_guiExitCode);
    }
    [self primaryAction:nil]; /* INTRO -> DEST */
    [NSTimer scheduledTimerWithTimeInterval:0.15
                                     target:self
                                   selector:@selector(autoStepInstallFired:)
                                   userInfo:nil
                                    repeats:NO];
}

- (void)autoStepInstallFired:(NSTimer *)timer {
    (void)timer;
    [self primaryAction:nil]; /* DEST -> INST */
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    if (_pendingPkgPath) {
        [self loadPackageAtPath:_pendingPkgPath];
    } else if (!_window) {
        [self buildWindow];
    }
    if (_autoInstall) {
        NSRect f = (_window && [_window contentView]) ? [[_window contentView] bounds] : NSZeroRect;
        printf("PKG_GUI_WINDOW_READY title=%s id=%s window=%dx%d\n",
               _pkg && _pkg->_title ? [_pkg->_title UTF8String] : "none",
               _pkg ? [[_pkg primaryIdentifier] UTF8String] : "none",
               (int)f.size.width, (int)f.size.height);
        fflush(stdout);
        [NSTimer scheduledTimerWithTimeInterval:0.20
                                         target:self
                                       selector:@selector(autoStepDestFired:)
                                       userInfo:nil
                                        repeats:NO];
    } else if (_smokeExitSeconds > 0.0) {
        [NSTimer scheduledTimerWithTimeInterval:_smokeExitSeconds
                                         target:self
                                       selector:@selector(smokeExitTimerFired:)
                                       userInfo:nil
                                        repeats:NO];
    }
}

- (BOOL)application:(NSApplication *)sender openFile:(NSString *)filename {
    (void)sender;
    [self loadPackageAtPath:filename];
    return YES;
}

- (void)application:(NSApplication *)application openURLs:(NSArray<NSURL *> *)urls {
    (void)application;
    if ([urls count] > 0) {
        [self loadPackageAtPath:[[urls objectAtIndex:0] path]];
    }
}

- (void)windowWillClose:(NSNotification *)notification {
    (void)notification;
    if (_pkg) [_pkg cleanupStaging];
    [NSApp terminate:nil];
}

@end

/* -------------------------------------------------------------------------- */
/* Headless / CLI Mode (--inspect, --install)                                 */
/* -------------------------------------------------------------------------- */

static int run_cli_inspect(const char *pkg_path) {
    NSString *err = nil;
    PkgPackage *pkg = PkgInspectPackage([NSString stringWithUTF8String:pkg_path], &err);
    if (!pkg) {
        fprintf(stderr, "PKG_INSPECT_ERROR: %s\n", [err UTF8String] ?: "unknown");
        return 1;
    }

    printf("PKG_KIND=%s\n", pkg->_isDistribution ? "distribution" : "component");
    printf("PKG_TITLE=%s\n", [pkg->_title UTF8String]);
    printf("PKG_ID=%s\n", [[pkg primaryIdentifier] UTF8String]);
    printf("PKG_VERSION=%s\n", [[pkg primaryVersion] UTF8String]);
    printf("PKG_INSTALL_LOCATION=%s\n", [[pkg primaryInstallLocation] UTF8String]);
    printf("PKG_INSTALL_KB=%llu\n", (unsigned long long)pkg->_totalInstallKBytes);
    printf("PKG_COMPONENT_COUNT=%lu\n", (unsigned long)[pkg->_components count]);
    for (PkgComponent *c in pkg->_components) {
        printf("PKG_COMPONENT id=%s version=%s install_location=%s install_kb=%llu\n",
               [c->_identifier UTF8String],
               [c->_version UTF8String],
               [c->_installLocation UTF8String],
               (unsigned long long)c->_installKBytes);
    }
    fflush(stdout);
    [pkg cleanupStaging];
    return 0;
}

static int run_cli_install(const char *pkg_path, const char *target_vol) {
    NSString *err = nil;
    PkgPackage *pkg = PkgInspectPackage([NSString stringWithUTF8String:pkg_path], &err);
    if (!pkg) {
        fprintf(stderr, "PKG_INSTALL_ERROR: %s\n", [err UTF8String] ?: "unknown");
        return 1;
    }

    __block int lastPct = -1;
    PkgInstallResult *res = PkgPerformInstall(pkg,
                                              [NSString stringWithUTF8String:target_vol ?: "/"],
                                              YES,
                                              ^(double pct, NSString *statusText) {
        int ipct = (int)pct;
        if (ipct != lastPct || ipct == 100) {
            lastPct = ipct;
            printf("PKG_PROGRESS %d%% %s\n", ipct, [statusText UTF8String] ?: "");
            fflush(stdout);
        }
    });

    if (!res->_success) {
        fprintf(stderr, "PKG_INSTALL_ERROR: %s\n", [res->_errorMessage UTF8String] ?: "unknown");
        [pkg cleanupStaging];
        return 1;
    }

    printf("PKG_INSTALLED_FILES=%lu\n", (unsigned long)res->_installedFileCount);
    printf("PKG_TARGET_VOLUME=%s\n", [res->_targetVolume UTF8String]);
    printf("PKG_PRIMARY_INSTALL_PATH=%s\n", [res->_primaryInstallPath UTF8String]);
    for (NSString *r in res->_receiptPaths) {
        printf("PKG_RECEIPT path=%s\n", [r UTF8String]);
    }
    for (NSUInteger i = 0; i < [res->_installedAppPaths count]; i++) {
        NSString *ap = [res->_installedAppPaths objectAtIndex:i];
        int st = (i < [res->_lsRegisterStatuses count])
            ? [[res->_lsRegisterStatuses objectAtIndex:i] intValue]
            : -1;
        printf("PKG_LS_REGISTER path=%s status=%d\n", [ap UTF8String], st);
    }
    printf("PKG_INSTALL_OK title=%s id=%s\n",
           [pkg->_title UTF8String],
           [[pkg primaryIdentifier] UTF8String]);
    fflush(stdout);
    [pkg cleanupStaging];
    return 0;
}

static void print_usage(void) {
    printf("Usage: Installer [--inspect <path.pkg> | --install <path.pkg> [--target <dir>] | <path.pkg>]\n");
}

int main(int argc, const char *argv[]) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    bool opt_inspect = false;
    bool opt_install = false;
    const char *pkg_path = NULL;
    const char *target_vol = "/";

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            [pool release];
            return 0;
        } else if (strcmp(a, "--inspect") == 0 && i + 1 < argc) {
            opt_inspect = true;
            pkg_path = argv[++i];
        } else if (strcmp(a, "--install") == 0 && i + 1 < argc) {
            opt_install = true;
            pkg_path = argv[++i];
        } else if (strcmp(a, "--target") == 0 && i + 1 < argc) {
            target_vol = argv[++i];
        } else if (a[0] == '-') {
            if (strncmp(a, "-psn_", 5) == 0) continue;
            fprintf(stderr, "Installer: unknown option %s\n", a);
            [pool release];
            return 2;
        } else {
            pkg_path = a;
        }
    }

    if (opt_inspect) {
        if (!pkg_path) {
            fprintf(stderr, "Installer: --inspect requires a .pkg path\n");
            [pool release];
            return 2;
        }
        int rc = run_cli_inspect(pkg_path);
        [pool release];
        return rc;
    }

    if (opt_install) {
        if (!pkg_path) {
            fprintf(stderr, "Installer: --install requires a .pkg path\n");
            [pool release];
            return 2;
        }
        int rc = run_cli_install(pkg_path, target_vol);
        [pool release];
        return rc;
    }

    /* Interactive AppKit 4-step GUI wizard mode (also handles single positional .pkg path) */
    NSApplication *app = [NSApplication sharedApplication];
    InstallerController *ctrl = [[InstallerController alloc] init];
    if (pkg_path) {
        [ctrl setInitialPackagePath:[NSString stringWithUTF8String:pkg_path]];
    }
    const char *smoke_env = getenv("INSTALLER_GUI_SMOKE_SECS");
    if (smoke_env && smoke_env[0]) {
        double secs = atof(smoke_env);
        if (secs > 0.0) [ctrl setSmokeExitSeconds:secs];
    }
    const char *auto_env = getenv("INSTALLER_GUI_AUTO_INSTALL");
    if (auto_env && strcmp(auto_env, "1") == 0) {
        [ctrl setAutoInstall:YES];
    }
    [app setDelegate:ctrl];
    [app run];

    int exit_rc = [ctrl guiExitCode];
    [ctrl release];
    [pool release];
    return exit_rc;
}
