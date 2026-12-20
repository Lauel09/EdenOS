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
/* Shared Appearance, Semantic Tokens & Vector Symbol Helpers                 */
/* -------------------------------------------------------------------------- */

static BOOL inst_is_dark_mode(void) {
    CFPreferencesSynchronize(kCFPreferencesAnyApplication,
                             kCFPreferencesCurrentUser,
                             kCFPreferencesAnyHost);
    CFPropertyListRef val = CFPreferencesCopyValue(CFSTR("AppleInterfaceStyle"),
                                                   kCFPreferencesAnyApplication,
                                                   kCFPreferencesCurrentUser,
                                                   kCFPreferencesAnyHost);
    BOOL isDark = NO;
    if (val != NULL) {
        if (CFGetTypeID(val) == CFStringGetTypeID()) {
            isDark = (CFStringCompare((CFStringRef)val, CFSTR("Dark"), kCFCompareCaseInsensitive) == kCFCompareEqualTo);
        }
        CFRelease(val);
    }
    return isDark;
}

/* EdenOS AppKit NSTextAlignment enum: Left=0, Right=1, Center=2 */
static const NSTextAlignment kEdenCenterAlignment = (NSTextAlignment)2;

static NSAppearance *inst_apply_appearance_dark(NSWindow *window, BOOL dark) {
    NSAppearance *app = [NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua)];
    if (app) {
        [NSAppearance setCurrentAppearance:app];
        if (NSApp) {
            [NSApp setAppearance:app];
        }
        if (window) {
            [window setAppearance:app];
        }
    }
    return app;
}

static NSAppearance *inst_apply_appearance(NSWindow *window) {
    return inst_apply_appearance_dark(window, inst_is_dark_mode());
}

static BOOL inst_view_is_dark(NSView *view) {
    NSAppearance *eff = view ? [view effectiveAppearance] : [NSApp effectiveAppearance];
    NSString *name = [eff name];
    if (name && [name rangeOfString:@"Dark" options:NSCaseInsensitiveSearch].location != NSNotFound) {
        return YES;
    }
    return inst_is_dark_mode();
}

static NSImage *inst_symbol_image(NSString *symbolName, CGFloat pointSize, NSColor *tintColor) {
    if (!symbolName || [symbolName length] == 0) return nil;
    if (![NSImage respondsToSelector:@selector(imageWithSystemSymbolName:accessibilityDescription:)]) {
        return nil;
    }
    NSImage *base = [NSImage imageWithSystemSymbolName:symbolName accessibilityDescription:symbolName];
    if (!base) return nil;
    if ([base respondsToSelector:@selector(imageWithSymbolConfiguration:)]) {
        Class cfgCls = NSClassFromString(@"NSImageSymbolConfiguration");
        if (cfgCls && [cfgCls respondsToSelector:@selector(configurationWithPointSize:weight:)]) {
            id cfg = [(id)cfgCls configurationWithPointSize:pointSize weight:(NSFontWeight)0.23];
            if (tintColor) {
                SEL hierSel = NSSelectorFromString(@"configurationWithHierarchicalColor:");
                if ([cfgCls respondsToSelector:hierSel]) {
                    id cCfg = [cfgCls performSelector:hierSel withObject:tintColor];
                    SEL applySel = NSSelectorFromString(@"configurationByApplyingConfiguration:");
                    if (cCfg && [cfg respondsToSelector:applySel]) {
                        id merged = [cfg performSelector:applySel withObject:cCfg];
                        if (merged) cfg = merged;
                    }
                }
            }
            NSImage *configured = [base imageWithSymbolConfiguration:(NSImageSymbolConfiguration *)cfg];
            if (configured) return configured;
        }
    }
    return base;
}

static void inst_set_needs_display_recursive(NSView *v) {
    if (!v) return;
    [v setNeedsDisplay:YES];
    for (NSView *sub in [v subviews]) {
        inst_set_needs_display_recursive(sub);
    }
}

static NSFont *inst_font(CGFloat size, CGFloat weight) {
    if ([NSFont respondsToSelector:@selector(systemFontOfSize:weight:)]) {
        return [NSFont systemFontOfSize:size weight:(NSFontWeight)weight];
    }
    return (weight >= 0.25) ? [NSFont boldSystemFontOfSize:size] : [NSFont systemFontOfSize:size];
}

static NSColor *inst_color_alpha(NSColor *c, CGFloat alpha) {
    if (!c) return [NSColor clearColor];
    @try {
        NSColor *rgb = [c colorUsingColorSpaceName:NSCalibratedRGBColorSpace];
        if (rgb) return [rgb colorWithAlphaComponent:alpha];
        return [c colorWithAlphaComponent:alpha];
    } @catch (NSException *e) {
        (void)e;
        return [NSColor colorWithCalibratedWhite:0.5 alpha:alpha];
    }
}

static NSColor *inst_separator_color(void) {
    if ([NSColor respondsToSelector:@selector(separatorColor)]) {
        return [NSColor separatorColor];
    }
    return inst_color_alpha([NSColor labelColor], 0.18);
}

static NSTextField *make_label(NSRect frame, NSString *text, CGFloat fontSize, BOOL bold, NSTextAlignment align) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:frame];
    [tf setStringValue:text ?: @""];
    [tf setBezeled:NO];
    [tf setBordered:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setAlignment:align];
    [tf setTextColor:[NSColor labelColor]];
    [tf setFont:(bold ? [NSFont boldSystemFontOfSize:fontSize] : [NSFont systemFontOfSize:fontSize])];
    return [tf autorelease];
}

/* -------------------------------------------------------------------------- */
/* Custom Modern Views (Step Rail, Content Pane, Grouped Cards, Action Bar)   */
/* -------------------------------------------------------------------------- */

@interface InstallerStepRailView : NSView {
    WizardStep _activeStep;
}
- (void)setActiveStep:(WizardStep)step;
@end

@implementation InstallerStepRailView
- (BOOL)isOpaque { return NO; }

- (void)setActiveStep:(WizardStep)step {
    _activeStep = step;
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    BOOL dark = inst_view_is_dark(self);

    /* Right-edge 1px vertical hairline separator */
    [inst_separator_color() setFill];
    NSRectFillUsingOperation(NSMakeRect(b.size.width - 1.0, 0.0, 1.0, b.size.height),
                             NSCompositingOperationSourceOver);

    /* Subtle section caption */
    NSDictionary *capAttrs = @{
        NSFontAttributeName: inst_font(11.0, 0.30),
        NSForegroundColorAttributeName: [NSColor secondaryLabelColor]
    };
    [@"INSTALLATION" drawAtPoint:NSMakePoint(18.0, b.size.height - 34.0) withAttributes:capAttrs];

    /* 4-Step vertical rail */
    NSArray *stepNames = @[@"Introduction", @"Destination", @"Installation", @"Summary"];
    CGFloat topY = b.size.height - 76.0;
    CGFloat rowStep = 38.0;
    CGFloat dotCenterX = 27.0;

    /* Vertical connector segments between step indicators */
    for (int i = 0; i < 3; i++) {
        CGFloat cy0 = topY - (CGFloat)i * rowStep + 11.0;
        CGFloat cy1 = topY - (CGFloat)(i + 1) * rowStep + 11.0;
        NSColor *lineColor = (i < (int)_activeStep)
            ? inst_color_alpha([NSColor systemGreenColor], 0.60)
            : inst_color_alpha([NSColor secondaryLabelColor], dark ? 0.38 : 0.34);
        [lineColor setFill];
        NSRectFillUsingOperation(NSMakeRect(dotCenterX - 0.75, cy1 + 9.0, 1.5, (cy0 - cy1) - 18.0),
                                 NSCompositingOperationSourceOver);
    }

    for (int i = 0; i < 4; i++) {
        CGFloat rowY = topY - (CGFloat)i * rowStep;
        CGFloat centerY = rowY + 11.0;
        BOOL isDone = (i < (int)_activeStep);
        BOOL isCurr = (i == (int)_activeStep);

        if (isCurr) {
            NSRect pill = NSMakeRect(10.0, rowY - 4.0, b.size.width - 22.0, 30.0);
            NSBezierPath *bp = [NSBezierPath bezierPathWithRoundedRect:pill xRadius:7.0 yRadius:7.0];
            [inst_color_alpha([NSColor labelColor], dark ? 0.11 : 0.07) setFill];
            [bp fill];
        }

        if (isDone) {
            NSImage *chk = inst_symbol_image(@"checkmark.circle.fill", 16.0, [NSColor systemGreenColor]);
            if (chk) {
                [chk drawInRect:NSMakeRect(dotCenterX - 8.5, centerY - 8.5, 17.0, 17.0)
                       fromRect:NSZeroRect
                      operation:NSCompositingOperationSourceOver
                       fraction:1.0];
            }
        } else if (isCurr) {
            NSRect outer = NSMakeRect(dotCenterX - 7.5, centerY - 7.5, 15.0, 15.0);
            NSBezierPath *op = [NSBezierPath bezierPathWithOvalInRect:outer];
            [[NSColor controlAccentColor] setFill];
            [op fill];
            NSRect inner = NSMakeRect(dotCenterX - 2.5, centerY - 2.5, 5.0, 5.0);
            NSBezierPath *ip = [NSBezierPath bezierPathWithOvalInRect:inner];
            [[NSColor whiteColor] setFill];
            [ip fill];
        } else {
            /* Upcoming step: crisp concentric hollow ring (filled outer + cutout inner for crisp Retina stroke) */
            NSRect outer = NSMakeRect(dotCenterX - 6.5, centerY - 6.5, 13.0, 13.0);
            NSBezierPath *op = [NSBezierPath bezierPathWithOvalInRect:outer];
            [inst_color_alpha([NSColor secondaryLabelColor], dark ? 0.65 : 0.55) setFill];
            [op fill];
            NSRect inner = NSMakeRect(dotCenterX - 4.5, centerY - 4.5, 9.0, 9.0);
            NSBezierPath *ip = [NSBezierPath bezierPathWithOvalInRect:inner];
            [inst_color_alpha([NSColor windowBackgroundColor], dark ? 0.80 : 0.85) setFill];
            [ip fill];
        }

        NSFont *lblFont = isCurr
            ? inst_font(13.0, 0.30)
            : inst_font(13.0, isDone ? 0.23 : 0.0);
        NSColor *lblColor = (isCurr || isDone) ? [NSColor labelColor] : [NSColor secondaryLabelColor];
        NSDictionary *attrs = @{
            NSFontAttributeName: lblFont,
            NSForegroundColorAttributeName: lblColor
        };
        NSString *name = [stepNames objectAtIndex:(NSUInteger)i];
        NSSize sz = [name sizeWithAttributes:attrs];
        [name drawAtPoint:NSMakePoint(44.0, floor(centerY - sz.height * 0.5) + 0.5) withAttributes:attrs];
    }

    /* Subtle package emblem watermark near bottom of sidebar */
    NSColor *wmColor = inst_color_alpha([NSColor labelColor], dark ? 0.14 : 0.10);
    NSImage *box = inst_symbol_image(@"shippingbox.fill", 48.0, wmColor);
    if (box) {
        [box drawInRect:NSMakeRect(floor((b.size.width - 52.0) * 0.5), 24.0, 52.0, 52.0)
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0];
    }
}
@end

@interface InstallerContentPaneView : NSView
@end

@implementation InstallerContentPaneView
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirtyRect);
}
@end

@interface InstallerCardView : NSView {
    NSString *_leadingSymbol;
    BOOL _useAccentTile;
}
- (void)setLeadingSymbol:(NSString *)sym useAccentTile:(BOOL)accentTile;
@end

@implementation InstallerCardView
- (void)dealloc {
    [_leadingSymbol release];
    [super dealloc];
}
- (BOOL)isOpaque { return NO; }
- (void)setLeadingSymbol:(NSString *)sym useAccentTile:(BOOL)accentTile {
    [_leadingSymbol release];
    _leadingSymbol = [sym copy];
    _useAccentTile = accentTile;
    [self setNeedsDisplay:YES];
}
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    BOOL dark = inst_view_is_dark(self);

    NSRect r = NSInsetRect(b, 0.5, 0.5);
    NSBezierPath *card = [NSBezierPath bezierPathWithRoundedRect:r xRadius:10.0 yRadius:10.0];
    [[NSColor controlBackgroundColor] setFill];
    [card fill];

    [inst_color_alpha(inst_separator_color(), dark ? 0.90 : 0.78) setStroke];
    [card setLineWidth:1.0];
    [card stroke];

    if (_leadingSymbol && [_leadingSymbol length] > 0) {
        CGFloat tile = 44.0;
        NSRect tr = NSMakeRect(16.0, floor((b.size.height - tile) * 0.5), tile, tile);
        NSColor *tint = _useAccentTile ? [NSColor controlAccentColor] : [NSColor systemGreenColor];
        NSBezierPath *sq = [NSBezierPath bezierPathWithRoundedRect:tr xRadius:10.0 yRadius:10.0];
        [inst_color_alpha(tint, dark ? 0.22 : 0.13) setFill];
        [sq fill];
        [inst_color_alpha(tint, dark ? 0.45 : 0.28) setStroke];
        [sq setLineWidth:1.0];
        [sq stroke];

        NSImage *sym = inst_symbol_image(_leadingSymbol, 22.0, tint);
        if (sym) {
            [sym drawInRect:NSMakeRect(tr.origin.x + 10.0, tr.origin.y + 10.0, 24.0, 24.0)
                   fromRect:NSZeroRect
                  operation:NSCompositingOperationSourceOver
                   fraction:1.0];
        }
    }
}
@end

@interface InstallerSummaryBadgeView : NSView {
    BOOL _success;
}
- (void)setSuccess:(BOOL)success;
@end

@implementation InstallerSummaryBadgeView
- (BOOL)isOpaque { return NO; }
- (void)setSuccess:(BOOL)success {
    _success = success;
    [self setNeedsDisplay:YES];
}
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    BOOL dark = inst_view_is_dark(self);
    NSColor *tint = _success ? [NSColor systemGreenColor] : [NSColor systemRedColor];

    CGFloat d = 56.0;
    NSRect ring = NSMakeRect(floor((b.size.width - d) * 0.5), floor((b.size.height - d) * 0.5), d, d);
    NSBezierPath *bg = [NSBezierPath bezierPathWithOvalInRect:ring];
    [inst_color_alpha(tint, dark ? 0.20 : 0.12) setFill];
    [bg fill];

    NSString *symName = _success ? @"checkmark.circle.fill" : @"xmark.circle.fill";
    NSImage *sym = inst_symbol_image(symName, 40.0, tint);
    if (sym) {
        [sym drawInRect:NSMakeRect(ring.origin.x + 8.0, ring.origin.y + 8.0, 40.0, 40.0)
               fromRect:NSZeroRect
              operation:NSCompositingOperationSourceOver
               fraction:1.0];
    }
}
@end

@interface InstallerFooterBar : NSView
@end

@implementation InstallerFooterBar
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = [self bounds];
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(b);
    [inst_separator_color() setFill];
    NSRectFillUsingOperation(NSMakeRect(0.0, b.size.height - 1.0, b.size.width, 1.0),
                             NSCompositingOperationSourceOver);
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
    NSView *_sidebarVEV;
    InstallerStepRailView *_stepRail;
    InstallerContentPaneView *_contentHost;
    InstallerFooterBar *_footerBar;
    NSView *_stepViews[4];

    /* Step 1: Intro */
    NSTextField *_introTitle;
    InstallerCardView *_introCard;
    NSTextField *_introPkgTitle;
    NSTextField *_introMeta;
    NSTextField *_introWelcome;

    /* Step 2: Destination */
    NSTextField *_destTitle;
    NSTextField *_destSub;
    InstallerCardView *_destCard;
    NSView *_volumeListHost;
    NSMutableArray *_volumeButtons;
    NSTextField *_destResolvedLabel;

    /* Step 3: Installation */
    NSTextField *_instHeadline;
    InstallerCardView *_instCard;
    NSProgressIndicator *_progressBar;
    NSTextField *_instStatusLabel;

    /* Step 4: Summary */
    InstallerSummaryBadgeView *_summaryBadgeView;
    NSTextField *_summaryHeadline;
    InstallerCardView *_summaryCard;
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
- (void)systemThemeDidChange:(NSNotification *)note;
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
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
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

- (void)applySemanticColors {
    [_introTitle setTextColor:[NSColor labelColor]];
    [_introPkgTitle setTextColor:[NSColor labelColor]];
    [_introMeta setTextColor:[NSColor secondaryLabelColor]];
    [_introWelcome setTextColor:[NSColor labelColor]];
    [_destTitle setTextColor:[NSColor labelColor]];
    [_destSub setTextColor:[NSColor secondaryLabelColor]];
    [_destResolvedLabel setTextColor:[NSColor secondaryLabelColor]];
    [_instHeadline setTextColor:[NSColor labelColor]];
    [_instStatusLabel setTextColor:[NSColor secondaryLabelColor]];
    [_summaryHeadline setTextColor:[NSColor labelColor]];
    [_summaryDetail setTextColor:[NSColor labelColor]];
}

- (void)applyThemeModeDark:(NSNumber *)darkObj {
    BOOL dark = darkObj ? [darkObj boolValue] : inst_is_dark_mode();
    inst_apply_appearance_dark(_window, dark);
    [self applySemanticColors];
    if (_window) {
        inst_set_needs_display_recursive([_window contentView]);
        [[[_window contentView] superview] setNeedsDisplay:YES];
        [_window displayIfNeeded];
    }
}

- (void)systemThemeDidChange:(NSNotification *)note {
    NSNumber *darkObj = nil;
    id styleObj = [note.userInfo objectForKey:@"AppleInterfaceStyle"];
    if ([styleObj isKindOfClass:[NSString class]]) {
        BOOL isDark = ([(NSString *)styleObj caseInsensitiveCompare:@"Dark"] == NSOrderedSame);
        darkObj = [NSNumber numberWithBool:isDark];
    }
    if ([NSThread isMainThread]) {
        [self applyThemeModeDark:darkObj];
    } else {
        [self performSelectorOnMainThread:@selector(applyThemeModeDark:) withObject:darkObj waitUntilDone:NO];
    }
}

- (void)refreshSidebar {
    [_stepRail setActiveStep:_step];
}

- (void)refreshButtonsAndStepView {
    for (int i = 0; i < 4; i++) {
        [_stepViews[i] setHidden:(i != (int)_step)];
    }
    [self refreshSidebar];

    if (_step == WIZARD_STEP_INTRO) {
        [_backButton setHidden:YES];
        [_openAppButton setHidden:YES];
        [_closeButton setFrame:NSMakeRect(20, 14, 88, 28)];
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
        [_closeButton setFrame:NSMakeRect(322, 14, 96, 28)];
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

    CGFloat y = 132.0;
    for (NSUInteger i = 0; i < [_volumes count] && y >= 8.0; i++) {
        PkgVolumeInfo *v = [_volumes objectAtIndex:i];
        NSString *label = [NSString stringWithFormat:@"%@ (%@) — %@ available",
                           v->_name, v->_mountPath, PkgFormatBytes(v->_freeBytes)];
        NSButton *btn = [[[NSButton alloc] initWithFrame:NSMakeRect(12, y, 368, 24)] autorelease];
        [btn setButtonType:NSButtonTypeRadio];
        [btn setTitle:label];
        [btn setTag:(NSInteger)i];
        [btn setState:(i == 0) ? NSControlStateValueOn : NSControlStateValueOff];
        [btn setTarget:self];
        [btn setAction:@selector(selectVolumeAction:)];
        [_volumeListHost addSubview:btn];
        [_volumeButtons addObject:btn];
        y -= 30.0;
    }
    [self updateDestinationLabel];
}

- (void)buildWindow {
    CGFloat winW = 620.0, winH = 440.0;
    CGFloat sideW = 180.0, rightW = winW - sideW, footerH = 56.0;

    NSRect screenRect = [[NSScreen mainScreen] visibleFrame];
    if (screenRect.size.width < winW || screenRect.size.height < winH) {
        screenRect = NSMakeRect(0, 0, 1280, 800);
    }
    CGFloat originX = floor(screenRect.origin.x + (screenRect.size.width - winW) * 0.5);
    CGFloat originY = floor(screenRect.origin.y + (screenRect.size.height - winH) * 0.5);

    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
    _window = [[NSWindow alloc] initWithContentRect:NSMakeRect(originX, originY, winW, winH)
                                          styleMask:style
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:_pkg ? [NSString stringWithFormat:@"Install %@", _pkg->_title] : @"Installer"];
    [_window setDelegate:self];
    inst_apply_appearance(_window);

    NSView *root = [_window contentView];

    /* Left Frosted NSVisualEffectView Sidebar (180x440 full height) */
    Class vevCls = NSClassFromString(@"NSVisualEffectView");
    if (!vevCls) vevCls = [NSView class];
    _sidebarVEV = [[[vevCls alloc] initWithFrame:NSMakeRect(0, 0, sideW, winH)] autorelease];
    if ([_sidebarVEV respondsToSelector:@selector(setMaterial:)]) {
        [(NSVisualEffectView *)_sidebarVEV setMaterial:NSVisualEffectMaterialSidebar];
        [(NSVisualEffectView *)_sidebarVEV setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
        [(NSVisualEffectView *)_sidebarVEV setState:NSVisualEffectStateFollowsWindowActiveState];
    }
    [root addSubview:_sidebarVEV];

    _stepRail = [[[InstallerStepRailView alloc] initWithFrame:NSMakeRect(0, 0, sideW, winH)] autorelease];
    [_sidebarVEV addSubview:_stepRail];

    /* Right Opaque Content Host (440x384 above action bar) */
    _contentHost = [[[InstallerContentPaneView alloc] initWithFrame:NSMakeRect(sideW, footerH, rightW, winH - footerH)] autorelease];
    [root addSubview:_contentHost];

    /* --- Step 1: Introduction --- */
    NSView *vIntro = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, rightW, winH - footerH)] autorelease];
    _introTitle = make_label(NSMakeRect(24, 330, rightW - 48, 30), @"Welcome to Installer", 20.0, YES, NSTextAlignmentLeft);
    [_introTitle setFont:inst_font(20.0, 0.30)];

    _introCard = [[[InstallerCardView alloc] initWithFrame:NSMakeRect(24, 240, rightW - 48, 76)] autorelease];
    [_introCard setLeadingSymbol:@"shippingbox.fill" useAccentTile:YES];
    _introPkgTitle = make_label(NSMakeRect(72, 40, rightW - 134, 20), @"Installer Package", 14.0, YES, NSTextAlignmentLeft);
    [_introPkgTitle setFont:inst_font(14.0, 0.30)];
    _introMeta = make_label(NSMakeRect(72, 16, rightW - 134, 20), @"Select a .pkg or .mpkg file to begin", 11.5, NO, NSTextAlignmentLeft);
    [_introCard addSubview:_introPkgTitle];
    [_introCard addSubview:_introMeta];

    _introWelcome = make_label(NSMakeRect(24, 24, rightW - 48, 200),
                               @"You will be guided through the steps necessary to install this software.",
                               12.5, NO, NSTextAlignmentLeft);
    [vIntro addSubview:_introTitle];
    [vIntro addSubview:_introCard];
    [vIntro addSubview:_introWelcome];
    _stepViews[0] = vIntro;
    [_contentHost addSubview:vIntro];

    /* --- Step 2: Destination --- */
    NSView *vDest = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, rightW, winH - footerH)] autorelease];
    _destTitle = make_label(NSMakeRect(24, 330, rightW - 48, 30), @"Select a Destination", 20.0, YES, NSTextAlignmentLeft);
    [_destTitle setFont:inst_font(20.0, 0.30)];
    _destSub = make_label(NSMakeRect(24, 304, rightW - 48, 20),
                          @"Select the disk where you want to install this software.",
                          12.5, NO, NSTextAlignmentLeft);

    _destCard = [[[InstallerCardView alloc] initWithFrame:NSMakeRect(24, 118, rightW - 48, 172)] autorelease];
    _volumeListHost = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, rightW - 48, 172)] autorelease];
    [_destCard addSubview:_volumeListHost];

    _destResolvedLabel = make_label(NSMakeRect(24, 82, rightW - 48, 22), @"Install location: /", 12.0, YES, NSTextAlignmentLeft);
    [_destResolvedLabel setFont:inst_font(12.0, 0.23)];

    [vDest addSubview:_destTitle];
    [vDest addSubview:_destSub];
    [vDest addSubview:_destCard];
    [vDest addSubview:_destResolvedLabel];
    _stepViews[1] = vDest;
    [_contentHost addSubview:vDest];

    /* --- Step 3: Installation --- */
    NSView *vInst = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, rightW, winH - footerH)] autorelease];
    _instHeadline = make_label(NSMakeRect(24, 330, rightW - 48, 30), @"Installing Software", 20.0, YES, NSTextAlignmentLeft);
    [_instHeadline setFont:inst_font(20.0, 0.30)];

    _instCard = [[[InstallerCardView alloc] initWithFrame:NSMakeRect(24, 178, rightW - 48, 124)] autorelease];
    [_instCard setLeadingSymbol:@"shippingbox.fill" useAccentTile:YES];
    _progressBar = [[[NSProgressIndicator alloc] initWithFrame:NSMakeRect(74, 62, rightW - 140, 12)] autorelease];
    [_progressBar setStyle:NSProgressIndicatorStyleBar];
    [_progressBar setIndeterminate:NO];
    [_progressBar setMinValue:0.0];
    [_progressBar setMaxValue:100.0];
    [_progressBar setDoubleValue:0.0];
    _instStatusLabel = make_label(NSMakeRect(74, 34, rightW - 140, 20), @"Preparing installation...", 12.0, NO, NSTextAlignmentLeft);
    [_instCard addSubview:_progressBar];
    [_instCard addSubview:_instStatusLabel];

    [vInst addSubview:_instHeadline];
    [vInst addSubview:_instCard];
    _stepViews[2] = vInst;
    [_contentHost addSubview:vInst];

    /* --- Step 4: Summary --- */
    NSView *vDone = [[[NSView alloc] initWithFrame:NSMakeRect(0, 0, rightW, winH - footerH)] autorelease];
    _summaryBadgeView = [[[InstallerSummaryBadgeView alloc] initWithFrame:NSMakeRect(floor((rightW - 64.0) * 0.5), 296, 64, 64)] autorelease];
    [_summaryBadgeView setSuccess:YES];
    _summaryHeadline = make_label(NSMakeRect(24, 258, rightW - 48, 28),
                                  @"The installation was successful",
                                  20.0, YES, kEdenCenterAlignment);
    [_summaryHeadline setFont:inst_font(20.0, 0.30)];

    _summaryCard = [[[InstallerCardView alloc] initWithFrame:NSMakeRect(24, 48, rightW - 48, 192)] autorelease];
    _summaryDetail = make_label(NSMakeRect(16, 14, rightW - 80, 164), @"", 12.5, NO, NSTextAlignmentLeft);
    [_summaryCard addSubview:_summaryDetail];

    [vDone addSubview:_summaryBadgeView];
    [vDone addSubview:_summaryHeadline];
    [vDone addSubview:_summaryCard];
    _stepViews[3] = vDone;
    [_contentHost addSubview:vDone];

    /* Bottom Action Bar (440x56 under right content pane) */
    _footerBar = [[[InstallerFooterBar alloc] initWithFrame:NSMakeRect(sideW, 0, rightW, footerH)] autorelease];

    _closeButton = [[[NSButton alloc] initWithFrame:NSMakeRect(20, 14, 88, 28)] autorelease];
    [_closeButton setTitle:@"Close"];
    [_closeButton setBezelStyle:NSBezelStyleRounded];
    [_closeButton setTarget:self];
    [_closeButton setAction:@selector(closeAction:)];
    [_footerBar addSubview:_closeButton];

    _backButton = [[[NSButton alloc] initWithFrame:NSMakeRect(216, 14, 96, 28)] autorelease];
    [_backButton setTitle:@"Go Back"];
    [_backButton setBezelStyle:NSBezelStyleRounded];
    [_backButton setTarget:self];
    [_backButton setAction:@selector(goBackAction:)];
    [_footerBar addSubview:_backButton];

    _openAppButton = [[[NSButton alloc] initWithFrame:NSMakeRect(204, 14, 108, 28)] autorelease];
    [_openAppButton setTitle:@"Open App"];
    [_openAppButton setBezelStyle:NSBezelStyleRounded];
    [_openAppButton setTarget:self];
    [_openAppButton setAction:@selector(openInstalledAppAction:)];
    [_footerBar addSubview:_openAppButton];

    _primaryButton = [[[NSButton alloc] initWithFrame:NSMakeRect(322, 14, 96, 28)] autorelease];
    [_primaryButton setTitle:@"Continue"];
    [_primaryButton setBezelStyle:NSBezelStyleRounded];
    [_primaryButton setKeyEquivalent:@"\r"];
    [_primaryButton setTarget:self];
    [_primaryButton setAction:@selector(primaryAction:)];
    [_footerBar addSubview:_primaryButton];

    [root addSubview:_footerBar];

    [self applySemanticColors];
    [self populateVolumes];
    [self refreshButtonsAndStepView];
    [_window makeKeyAndOrderFront:nil];
    [_window displayIfNeeded];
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
        [_introPkgTitle setStringValue:[NSString stringWithFormat:@"%@  ·  v%@", _pkg->_title, [_pkg primaryVersion]]];
        [_introMeta setStringValue:[NSString stringWithFormat:
                                    @"%@  ·  %@  ·  %@",
                                    kind,
                                    [_pkg primaryIdentifier],
                                    PkgFormatBytes(_pkg->_totalInstallKBytes * 1024ULL)]];
        [_introWelcome setStringValue:_pkg->_welcomeText ?: @"You will be guided through the steps necessary to install this software.\n\nClick Continue to choose a destination volume and begin installation."];
        [self updateDestinationLabel];
    } else {
        [_window setTitle:@"Installer"];
        [_introTitle setStringValue:@"Unable to Open Package"];
        [_introPkgTitle setStringValue:@"Package Error"];
        [_introMeta setStringValue:path ?: @""];
        [_introWelcome setStringValue:err ?: @"The installer package could not be opened."];
    }

    _step = WIZARD_STEP_INTRO;
    [self applySemanticColors];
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
    [_instHeadline setStringValue:[NSString stringWithFormat:@"Installing %@", _pkg->_title]];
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
                [_summaryBadgeView setSuccess:YES];
                [_summaryHeadline setStringValue:@"The installation was successful"];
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
                [_summaryBadgeView setSuccess:NO];
                [_summaryHeadline setStringValue:@"The installation failed"];
                [_summaryDetail setStringValue:res->_errorMessage ?: @"An unknown error occurred during installation."];
            }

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
    [[NSDistributedNotificationCenter defaultCenter]
        addObserver:self
           selector:@selector(systemThemeDidChange:)
               name:@"AppleInterfaceThemeChangedNotification"
             object:nil];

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
