/* SPDX-License-Identifier: MPL-2.0 */
#import "SSPaneViews.h"
#import "SSBackend.h"
#import "SSTheme.h"

/* ---- Shared UI Helper Functions ---- */

static NSTextField *SSMakeLabel(NSRect frame, NSString *text, CGFloat fontSize, BOOL bold, NSColor *color) {
    NSTextField *tf = [[NSTextField alloc] initWithFrame:frame];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setStringValue:(text ?: @"")];
    [tf setFont:(bold ? [NSFont boldSystemFontOfSize:fontSize] : [NSFont systemFontOfSize:fontSize])];
    [tf setTextColor:color];
    return tf;
}

static SSFlippedView *SSMakeCard(NSRect frame) {
    SSTheme *th = [SSTheme currentTheme];
    SSFlippedView *card = [[SSFlippedView alloc] initWithFrame:frame];
    card.fillColor = th.cardBackground;
    card.borderColor = th.cardBorder;
    card.cornerRadius = 10.0;
    [card setAutoresizingMask:NSViewWidthSizable];
    return card;
}

static NSView *SSMakeSeparator(NSRect frame) {
    SSFlippedView *sep = [[SSFlippedView alloc] initWithFrame:frame];
    sep.fillColor = [SSTheme currentTheme].dividerColor;
    [sep setAutoresizingMask:NSViewWidthSizable];
    return sep;
}

static void SSAddKeyValueRow(SSFlippedView *card, CGFloat y, CGFloat cardW, NSString *key, NSString *value, BOOL addDivider) {
    SSTheme *th = [SSTheme currentTheme];
    NSTextField *k = SSMakeLabel(NSMakeRect(16, y + 9, 180, 18), key, 13.0, NO, th.primaryText);
    NSTextField *v = SSMakeLabel(NSMakeRect(200, y + 9, cardW - 216, 18), value ?: @"—", 13.0, NO, th.secondaryText);
    [v setAlignment:NSTextAlignmentRight];
    [v setAutoresizingMask:NSViewWidthSizable];
    [card addSubview:k];
    [card addSubview:v];
    if (addDivider) {
        [card addSubview:SSMakeSeparator(NSMakeRect(16, y + 36, cardW - 32, 1))];
    }
}

/* ---- Avatar Circle View ---- */

@interface SSAvatarView : NSView
@property (nonatomic, copy) NSString *initials;
@property (nonatomic, strong) NSColor *circleColor;
@end

@implementation SSAvatarView

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect b = NSInsetRect([self bounds], 2, 2);
    NSBezierPath *circle = [NSBezierPath bezierPathWithOvalInRect:b];
    [(self.circleColor ?: [SSTheme currentTheme].accentColor) setFill];
    [circle fill];

    NSDictionary *attrs = @{
        NSFontAttributeName: [NSFont boldSystemFontOfSize:22.0],
        NSForegroundColorAttributeName: [NSColor whiteColor]
    };
    NSString *txt = self.initials ?: @"U";
    NSSize sz = [txt sizeWithAttributes:attrs];
    NSPoint pt = NSMakePoint(NSMidX(b) - sz.width * 0.5, NSMidY(b) - sz.height * 0.5);
    [txt drawAtPoint:pt withAttributes:attrs];
}

@end

/* ---- Base Pane Controller ---- */

@interface SSBasePaneController ()
@property (nonatomic, assign) CGFloat contentWidth;
@end

@implementation SSBasePaneController

- (instancetype)initWithWidth:(CGFloat)width {
    self = [super init];
    if (self) {
        _contentWidth = (width > 360.0) ? width : 540.0;
        SSFlippedView *v = [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, _contentWidth, 560)];
        v.fillColor = [SSTheme currentTheme].detailBackground;
        [v setAutoresizingMask:NSViewWidthSizable];
        _rootView = v;
    }
    return self;
}

- (NSView *)view {
    return self.rootView;
}

- (void)rebuildUI {
    /* Subclasses override */
}

- (void)reloadData {
    [self rebuildUI];
}

- (void)applyTheme {
    if ([self.rootView isKindOfClass:[SSFlippedView class]]) {
        ((SSFlippedView *)self.rootView).fillColor = [SSTheme currentTheme].detailBackground;
    }
    [self rebuildUI];
    [self.rootView setNeedsDisplay:YES];
}

- (CGFloat)addHeaderToView:(SSFlippedView *)container title:(NSString *)title subtitle:(NSString *)subtitle {
    SSTheme *th = [SSTheme currentTheme];
    CGFloat w = container.bounds.size.width;
    NSTextField *t = SSMakeLabel(NSMakeRect(24, 20, w - 48, 28), title, 20.0, YES, th.primaryText);
    [t setAutoresizingMask:NSViewWidthSizable];
    [container addSubview:t];

    CGFloat y = 50.0;
    if (subtitle.length > 0) {
        NSTextField *s = SSMakeLabel(NSMakeRect(24, 48, w - 48, 18), subtitle, 12.0, NO, th.secondaryText);
        [s setAutoresizingMask:NSViewWidthSizable];
        [container addSubview:s];
        y = 74.0;
    }
    return y;
}

- (void)clearRootSubviews {
    NSArray *subs = [[self.rootView subviews] copy];
    for (NSView *v in subs) {
        [v removeFromSuperview];
    }
}

@end

/* ========================================================================= */
/* 1. General -> About Pane                                                  */
/* ========================================================================= */

@implementation SSAboutPaneController

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"About" subtitle:@"Hardware, operating system, and storage overview"];

    SSAboutInfo *info = [[SSBackend sharedBackend] readAboutInfo];

    /* Top hero card */
    SSFlippedView *hero = SSMakeCard(NSMakeRect(24, y, cardW, 74));
    SSAvatarView *badge = [[SSAvatarView alloc] initWithFrame:NSMakeRect(16, 13, 48, 48)];
    badge.initials = @"E";
    badge.circleColor = th.accentColor;
    [hero addSubview:badge];

    NSTextField *osTitle = SSMakeLabel(NSMakeRect(76, 16, cardW - 92, 22),
                                       [NSString stringWithFormat:@"%@ (%@)", info.osName, info.architecture],
                                       16.0, YES, th.primaryText);
    [osTitle setAutoresizingMask:NSViewWidthSizable];
    [hero addSubview:osTitle];

    NSTextField *osSub = SSMakeLabel(NSMakeRect(76, 40, cardW - 92, 18),
                                     [NSString stringWithFormat:@"Kernel %@ • Build %@ • %@",
                                      info.osRelease, info.osVersion, info.hostname],
                                     12.0, NO, th.secondaryText);
    [osSub setAutoresizingMask:NSViewWidthSizable];
    [hero addSubview:osSub];
    [root addSubview:hero];
    y += 90.0;

    /* Hardware & Storage card */
    NSString *memStr = [SSBackend formatBytes:info.memoryBytes];
    NSString *cpuStr = [NSString stringWithFormat:@"%@ (%d cores)", info.cpuBrand, info.cpuCount];
    NSString *diskStr = [NSString stringWithFormat:@"%@ available of %@",
                         [SSBackend formatBytes:info.diskFreeBytes],
                         [SSBackend formatBytes:info.diskTotalBytes]];

    CGFloat cardH = 37.0 * 6.0;
    SSFlippedView *specCard = SSMakeCard(NSMakeRect(24, y, cardW, cardH));
    SSAddKeyValueRow(specCard, 0,     cardW, @"Model",        info.hwModel,        YES);
    SSAddKeyValueRow(specCard, 37,    cardW, @"Processor",    cpuStr,              YES);
    SSAddKeyValueRow(specCard, 74,    cardW, @"Architecture", info.architecture,   YES);
    SSAddKeyValueRow(specCard, 111,   cardW, @"Memory",       memStr,              YES);
    SSAddKeyValueRow(specCard, 148,   cardW, @"Storage (/)",  diskStr,             YES);
    SSAddKeyValueRow(specCard, 185,   cardW, @"Display",      info.displaySummary, NO);
    [root addSubview:specCard];
    y += cardH + 24.0;

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end

/* ========================================================================= */
/* 2. Wallpaper & Appearance Pane                                            */
/* ========================================================================= */

@interface SSAppearancePaneController ()
@property (nonatomic, strong) NSArray<NSString *> *wallpaperPaths;
@property (nonatomic, strong) NSTextField *statusLabel;
@end

@implementation SSAppearancePaneController

- (void)selectLightMode:(id)sender {
    (void)sender;
    [[SSBackend sharedBackend] setDarkMode:NO];
}

- (void)selectDarkMode:(id)sender {
    (void)sender;
    [[SSBackend sharedBackend] setDarkMode:YES];
}

- (void)selectWallpaperButton:(NSButton *)sender {
    NSInteger idx = [sender tag];
    if (idx < 0 || (NSUInteger)idx >= self.wallpaperPaths.count) return;
    NSString *path = self.wallpaperPaths[(NSUInteger)idx];
    [[SSBackend sharedBackend] setSelectedWallpaperPath:path];
    [self rebuildUI];
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"Wallpaper & Appearance"
                             subtitle:@"Choose Light or Dark appearance and desktop picture"];

    BOOL dark = [[SSBackend sharedBackend] isDarkMode];

    /* Appearance card */
    SSFlippedView *appCard = SSMakeCard(NSMakeRect(24, y, cardW, 88));
    [appCard addSubview:SSMakeLabel(NSMakeRect(16, 14, 220, 18), @"Appearance", 13.0, YES, th.primaryText)];
    [appCard addSubview:SSMakeLabel(NSMakeRect(16, 36, 260, 16),
                                    dark ? @"Current: Dark Mode" : @"Current: Light Mode",
                                    12.0, NO, th.secondaryText)];

    NSButton *lightBtn = [[NSButton alloc] initWithFrame:NSMakeRect(cardW - 196, 24, 86, 32)];
    [lightBtn setTitle:(!dark ? @"✓ Light" : @"Light")];
    [lightBtn setBezelStyle:NSRoundedBezelStyle];
    [lightBtn setTarget:self];
    [lightBtn setAction:@selector(selectLightMode:)];
    [lightBtn setAutoresizingMask:NSViewMinXMargin];
    [appCard addSubview:lightBtn];

    NSButton *darkBtn = [[NSButton alloc] initWithFrame:NSMakeRect(cardW - 102, 24, 86, 32)];
    [darkBtn setTitle:(dark ? @"✓ Dark" : @"Dark")];
    [darkBtn setBezelStyle:NSRoundedBezelStyle];
    [darkBtn setTarget:self];
    [darkBtn setAction:@selector(selectDarkMode:)];
    [darkBtn setAutoresizingMask:NSViewMinXMargin];
    [appCard addSubview:darkBtn];

    [root addSubview:appCard];
    y += 104.0;

    /* Wallpaper grid card */
    self.wallpaperPaths = [[SSBackend sharedBackend] availableWallpaperPaths];
    NSString *selected = [[SSBackend sharedBackend] selectedWallpaperPath];

    NSUInteger cols = 2;
    NSUInteger rows = (self.wallpaperPaths.count + cols - 1) / cols;
    if (rows == 0) rows = 1;
    CGFloat tileW = (cardW - 48.0) / 2.0;
    CGFloat tileH = 128.0;
    CGFloat gridCardH = 56.0 + rows * (tileH + 14.0) + 16.0;

    SSFlippedView *wpCard = SSMakeCard(NSMakeRect(24, y, cardW, gridCardH));
    [wpCard addSubview:SSMakeLabel(NSMakeRect(16, 14, cardW - 32, 18), @"Desktop Pictures", 13.0, YES, th.primaryText)];
    NSString *selName = selected ? [[selected lastPathComponent] stringByDeletingPathExtension] : @"None";
    self.statusLabel = SSMakeLabel(NSMakeRect(16, 34, cardW - 32, 16),
                                   [NSString stringWithFormat:@"Selected: %@", selName],
                                   12.0, NO, th.secondaryText);
    [wpCard addSubview:self.statusLabel];

    if (self.wallpaperPaths.count == 0) {
        [wpCard addSubview:SSMakeLabel(NSMakeRect(16, 68, cardW - 32, 20),
                                       @"No wallpapers found in /System/Library/Desktop Pictures",
                                       12.0, NO, th.secondaryText)];
    } else {
        for (NSUInteger i = 0; i < self.wallpaperPaths.count; i++) {
            NSString *path = self.wallpaperPaths[i];
            NSString *title = [[path lastPathComponent] stringByDeletingPathExtension];
            BOOL isSel = (selected && [selected isEqualToString:path]);

            NSUInteger r = i / cols;
            NSUInteger c = i % cols;
            CGFloat tx = 16.0 + c * (tileW + 16.0);
            CGFloat ty = 58.0 + r * (tileH + 14.0);

            SSFlippedView *tile = [[SSFlippedView alloc] initWithFrame:NSMakeRect(tx, ty, tileW, tileH)];
            tile.fillColor = th.detailBackground;
            tile.borderColor = isSel ? th.accentColor : th.cardBorder;
            tile.cornerRadius = 8.0;

            NSImageView *iv = [[NSImageView alloc] initWithFrame:NSMakeRect(6, 6, tileW - 12, 86)];
            [iv setImageScaling:NSImageScaleAxesIndependently];
            NSImage *thumb = [[SSBackend sharedBackend] thumbnailForWallpaperPath:path maxPixelSize:320];
            if (thumb) [iv setImage:thumb];
            [tile addSubview:iv];

            NSButton *pickBtn = [[NSButton alloc] initWithFrame:NSMakeRect(6, 96, tileW - 12, 24)];
            [pickBtn setTitle:(isSel ? [NSString stringWithFormat:@"✓ %@", title] : title)];
            [pickBtn setBezelStyle:NSRoundedBezelStyle];
            [pickBtn setTag:(NSInteger)i];
            [pickBtn setTarget:self];
            [pickBtn setAction:@selector(selectWallpaperButton:)];
            [tile addSubview:pickBtn];

            [wpCard addSubview:tile];
        }
    }

    [root addSubview:wpCard];
    y += gridCardH + 24.0;

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end

/* ========================================================================= */
/* 3. Displays Pane (CoreGraphics + 15-second Revert Timer)                  */
/* ========================================================================= */

@interface SSDisplaysPaneController ()
@property (nonatomic, strong) NSArray<SSDisplayModeInfo *> *modes;
@property (nonatomic, assign) NSInteger selectedModeIndex;
@property (nonatomic, strong) NSButton *hidpiCheckbox;
@property (nonatomic, strong) NSTextField *statusLabel;
@property (nonatomic, strong) SSFlippedView *revertBanner;
@property (nonatomic, strong) NSTextField *revertLabel;
@property (nonatomic, strong) NSTimer *revertTimer;
@property (nonatomic, strong) SSDisplayModeInfo *previousMode;
@property (nonatomic, assign) double previousScale;
@property (nonatomic, assign, readwrite) NSInteger revertCountdownSeconds;
@property (nonatomic, assign, readwrite) BOOL isRevertTimerActive;
@end

@implementation SSDisplaysPaneController

- (instancetype)initWithWidth:(CGFloat)width {
    self = [super initWithWidth:width];
    if (self) {
        _selectedModeIndex = -1;
    }
    return self;
}

- (void)dealloc {
    [self _cancelRevertTimer];
}

- (void)willDisappear {
    /* If user navigates away while unconfirmed, keep timer running so auto-revert still protects them. */
}

- (void)_cancelRevertTimer {
    if (self.revertTimer) {
        [self.revertTimer invalidate];
        self.revertTimer = nil;
    }
    self.isRevertTimerActive = NO;
    self.revertCountdownSeconds = 0;
}

- (void)triggerRevertTimerForPreviousMode:(id)prevMode previousScale:(double)prevScale {
    [self _cancelRevertTimer];
    self.previousMode = (SSDisplayModeInfo *)prevMode;
    self.previousScale = prevScale;
    self.revertCountdownSeconds = 15;
    self.isRevertTimerActive = YES;
    self.revertTimer = [NSTimer scheduledTimerWithTimeInterval:1.0
                                                        target:self
                                                      selector:@selector(_onRevertTick:)
                                                      userInfo:nil
                                                       repeats:YES];
    [self rebuildUI];
}

- (void)_onRevertTick:(NSTimer *)timer {
    (void)timer;
    self.revertCountdownSeconds -= 1;
    if (self.revertCountdownSeconds <= 0) {
        [self revertDisplayChange:nil];
    } else if (self.revertLabel) {
        [self.revertLabel setStringValue:[NSString stringWithFormat:@"Display settings changed. Reverting in %ld seconds unless confirmed.",
                                          (long)self.revertCountdownSeconds]];
    }
}

- (void)confirmDisplayChange:(id)sender {
    (void)sender;
    [self _cancelRevertTimer];
    self.previousMode = nil;
    [self rebuildUI];
}

- (void)revertDisplayChange:(id)sender {
    (void)sender;
    SSDisplayModeInfo *prev = self.previousMode;
    double prevScale = self.previousScale;
    [self _cancelRevertTimer];
    self.previousMode = nil;
    if (prev) {
        [[SSBackend sharedBackend] applyDisplayMode:prev error:nil];
    }
    if (prevScale >= 1.0) {
        [[SSBackend sharedBackend] setDisplayScaleFactor:prevScale];
    }
    self.selectedModeIndex = -1;
    [self rebuildUI];
}

- (void)selectResolutionRow:(NSButton *)sender {
    NSInteger idx = [sender tag];
    if (idx < 0 || (NSUInteger)idx >= self.modes.count) return;
    self.selectedModeIndex = idx;
    [self rebuildUI];
}

- (void)applySelectedDisplaySettings:(id)sender {
    (void)sender;
    NSInteger idx = self.selectedModeIndex;
    if (idx < 0 || (NSUInteger)idx >= self.modes.count) idx = 0;
    if (self.modes.count == 0) return;

    SSDisplayModeInfo *prevMode = [[SSBackend sharedBackend] currentDisplayMode];
    double prevScale = [[SSBackend sharedBackend] displayScaleFactor];

    SSDisplayModeInfo *chosen = self.modes[(NSUInteger)idx];
    double chosenScale = ([self.hidpiCheckbox state] == NSOnState) ? 2.0 : 1.0;

    NSString *err = nil;
    [[SSBackend sharedBackend] applyDisplayMode:chosen error:&err];
    [[SSBackend sharedBackend] setDisplayScaleFactor:chosenScale];

    [self triggerRevertTimerForPreviousMode:prevMode previousScale:prevScale];
    if (err && self.statusLabel) {
        [self.statusLabel setStringValue:err];
    }
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"Displays"
                             subtitle:@"Resolution, HiDPI scaling, and safe 15-second mode confirmation"];

    if (self.isRevertTimerActive) {
        SSFlippedView *banner = [[SSFlippedView alloc] initWithFrame:NSMakeRect(24, y, cardW, 74)];
        banner.fillColor = th.bannerBackground;
        banner.borderColor = th.cardBorder;
        banner.cornerRadius = 8.0;
        [banner setAutoresizingMask:NSViewWidthSizable];

        self.revertLabel = SSMakeLabel(NSMakeRect(14, 10, cardW - 28, 20),
                                       [NSString stringWithFormat:@"Display settings changed. Reverting in %ld seconds unless confirmed.",
                                        (long)self.revertCountdownSeconds],
                                       12.5, YES, th.bannerText);
        [self.revertLabel setAutoresizingMask:NSViewWidthSizable];
        [banner addSubview:self.revertLabel];

        NSButton *keepBtn = [[NSButton alloc] initWithFrame:NSMakeRect(14, 38, 120, 26)];
        [keepBtn setTitle:@"Keep Changes"];
        [keepBtn setBezelStyle:NSRoundedBezelStyle];
        [keepBtn setTarget:self];
        [keepBtn setAction:@selector(confirmDisplayChange:)];
        [banner addSubview:keepBtn];

        NSButton *revBtn = [[NSButton alloc] initWithFrame:NSMakeRect(144, 38, 110, 26)];
        [revBtn setTitle:@"Revert Now"];
        [revBtn setBezelStyle:NSRoundedBezelStyle];
        [revBtn setTarget:self];
        [revBtn setAction:@selector(revertDisplayChange:)];
        [banner addSubview:revBtn];

        self.revertBanner = banner;
        [root addSubview:banner];
        y += 88.0;
    }

    SSBackend *be = [SSBackend sharedBackend];
    CGDirectDisplayID disp = [be mainDisplayID];
    SSDisplayModeInfo *cur = [be currentDisplayMode];
    self.modes = [be availableDisplayModes];
    double scale = [be displayScaleFactor];

    if (self.selectedModeIndex < 0 || (NSUInteger)self.selectedModeIndex >= self.modes.count) {
        self.selectedModeIndex = 0;
        for (NSUInteger i = 0; i < self.modes.count; i++) {
            SSDisplayModeInfo *m = self.modes[i];
            if (m.width == cur.width && m.height == cur.height) {
                self.selectedModeIndex = (NSInteger)i;
                break;
            }
        }
    }

    SSFlippedView *infoCard = SSMakeCard(NSMakeRect(24, y, cardW, 74));
    SSAddKeyValueRow(infoCard, 0, cardW, @"Active Display",
                     [NSString stringWithFormat:@"Display #%u (%lu x %lu)",
                      (unsigned)disp, (unsigned long)cur.width, (unsigned long)cur.height], YES);
    SSAddKeyValueRow(infoCard, 37, cardW, @"Scale Factor",
                     (scale >= 1.5) ? @"2.0x (HiDPI Retina)" : @"1.0x (Standard)", NO);
    [root addSubview:infoCard];
    y += 90.0;

    CGFloat modeRowsH = MAX((NSUInteger)1, self.modes.count) * 30.0;
    CGFloat ctrlH = 44.0 + modeRowsH + 86.0;
    SSFlippedView *ctrlCard = SSMakeCard(NSMakeRect(24, y, cardW, ctrlH));
    [ctrlCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 20), @"Resolution", 13.0, YES, th.primaryText)];

    for (NSUInteger i = 0; i < self.modes.count; i++) {
        SSDisplayModeInfo *m = self.modes[i];
        BOOL isSel = ((NSInteger)i == self.selectedModeIndex);
        NSButton *rowBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 38 + i * 30.0, cardW - 32, 26)];
        [rowBtn setBezelStyle:NSRoundedBezelStyle];
        [rowBtn setTitle:(isSel ? [NSString stringWithFormat:@"✓ %@", [m label]] : [m label])];
        [rowBtn setTag:(NSInteger)i];
        [rowBtn setTarget:self];
        [rowBtn setAction:@selector(selectResolutionRow:)];
        [rowBtn setAutoresizingMask:NSViewWidthSizable];
        [ctrlCard addSubview:rowBtn];
    }

    CGFloat bottomY = 44.0 + modeRowsH;
    self.hidpiCheckbox = [[NSButton alloc] initWithFrame:NSMakeRect(16, bottomY, cardW - 32, 22)];
    [self.hidpiCheckbox setButtonType:NSSwitchButton];
    [self.hidpiCheckbox setTitle:@"Enable HiDPI (2x) Retina Scaling"];
    [self.hidpiCheckbox setState:(scale >= 1.5 ? NSOnState : NSOffState)];
    [ctrlCard addSubview:self.hidpiCheckbox];

    NSButton *applyBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, bottomY + 34.0, 160, 30)];
    [applyBtn setTitle:@"Apply Display Mode"];
    [applyBtn setBezelStyle:NSRoundedBezelStyle];
    [applyBtn setTarget:self];
    [applyBtn setAction:@selector(applySelectedDisplaySettings:)];
    [ctrlCard addSubview:applyBtn];

    self.statusLabel = SSMakeLabel(NSMakeRect(186, bottomY + 40.0, cardW - 202, 18),
                                   @"Changes auto-revert in 15s if unconfirmed",
                                   11.5, NO, th.secondaryText);
    [self.statusLabel setAutoresizingMask:NSViewWidthSizable];
    [ctrlCard addSubview:self.statusLabel];

    [root addSubview:ctrlCard];
    y += ctrlH + 24.0;

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end

/* ========================================================================= */
/* 4. Sound Pane (CoreAudio HAL)                                             */
/* ========================================================================= */

@interface SSSoundPaneController ()
@property (nonatomic, strong) NSSlider *volumeSlider;
@property (nonatomic, strong) NSTextField *volumeReadout;
@property (nonatomic, strong) NSButton *muteCheckbox;
@property (nonatomic, strong) NSTextField *soundStatusLabel;
@end

@implementation SSSoundPaneController

- (void)dealloc {
    [[SSBackend sharedBackend] stopAudioPropertyListener];
}

- (void)willDisappear {
    [[SSBackend sharedBackend] stopAudioPropertyListener];
}

- (void)_updateVolumeReadout {
    SSBackend *be = [SSBackend sharedBackend];
    float vol = [be masterVolumeScalar];
    float db = [be masterVolumeDecibels];
    BOOL muted = [be isMuted];
    if (self.volumeSlider) [self.volumeSlider setFloatValue:vol * 100.0f];
    if (self.muteCheckbox) [self.muteCheckbox setState:(muted ? NSOnState : NSOffState)];
    if (self.volumeReadout) {
        [self.volumeReadout setStringValue:[NSString stringWithFormat:@"%d%% (%.1f dB)%@",
                                            (int)roundf(vol * 100.0f), db, muted ? @" [Muted]" : @""]];
    }
}

- (void)volumeChanged:(NSSlider *)sender {
    float scalar = [sender floatValue] / 100.0f;
    [[SSBackend sharedBackend] setMasterVolumeScalar:scalar];
    [self _updateVolumeReadout];
}

- (void)muteToggled:(NSButton *)sender {
    BOOL muted = ([sender state] == NSOnState);
    [[SSBackend sharedBackend] setMuted:muted];
    [self _updateVolumeReadout];
}

- (void)playTestSound:(id)sender {
    (void)sender;
    BOOL ok = [[SSBackend sharedBackend] playTestAlertSound];
    if (self.soundStatusLabel) {
        [self.soundStatusLabel setStringValue:ok ? @"Played PCM alert chime via CoreAudio HAL." : @"Audio output device unavailable."];
    }
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"Sound"
                             subtitle:@"Output devices, master volume, mute, and live CoreAudio HAL sync"];

    SSBackend *be = [SSBackend sharedBackend];
    NSArray<SSAudioDeviceInfo *> *devs = [be outputAudioDevices];

    /* Output devices card */
    CGFloat devCardH = 44.0 + MAX((NSUInteger)1, devs.count) * 32.0;
    SSFlippedView *devCard = SSMakeCard(NSMakeRect(24, y, cardW, devCardH));
    [devCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"Output Devices", 13.0, YES, th.primaryText)];

    if (devs.count == 0) {
        [devCard addSubview:SSMakeLabel(NSMakeRect(16, 40, cardW - 32, 18),
                                        @"No CoreAudio output devices detected", 12.5, NO, th.secondaryText)];
    } else {
        for (NSUInteger i = 0; i < devs.count; i++) {
            SSAudioDeviceInfo *d = devs[i];
            NSString *rowTxt = [NSString stringWithFormat:@"%@%@ (ID %u)",
                                d.isDefaultOutput ? @"● " : @"○ ",
                                d.name, (unsigned)d.deviceID];
            [devCard addSubview:SSMakeLabel(NSMakeRect(16, 40 + i * 30, cardW - 32, 20),
                                            rowTxt, 13.0, d.isDefaultOutput,
                                            d.isDefaultOutput ? th.primaryText : th.secondaryText)];
        }
    }
    [root addSubview:devCard];
    y += devCardH + 16.0;

    /* Volume & Mute card */
    SSFlippedView *volCard = SSMakeCard(NSMakeRect(24, y, cardW, 154));
    [volCard addSubview:SSMakeLabel(NSMakeRect(16, 14, 140, 18), @"Output Volume", 13.0, YES, th.primaryText)];

    self.volumeReadout = SSMakeLabel(NSMakeRect(160, 14, cardW - 176, 18), @"", 12.5, NO, th.secondaryText);
    [self.volumeReadout setAlignment:NSTextAlignmentRight];
    [self.volumeReadout setAutoresizingMask:NSViewWidthSizable];
    [volCard addSubview:self.volumeReadout];

    self.volumeSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 42, cardW - 32, 24)];
    [self.volumeSlider setMinValue:0.0];
    [self.volumeSlider setMaxValue:100.0];
    [self.volumeSlider setContinuous:YES];
    [self.volumeSlider setTarget:self];
    [self.volumeSlider setAction:@selector(volumeChanged:)];
    [self.volumeSlider setAutoresizingMask:NSViewWidthSizable];
    [volCard addSubview:self.volumeSlider];

    self.muteCheckbox = [[NSButton alloc] initWithFrame:NSMakeRect(16, 76, 160, 22)];
    [self.muteCheckbox setButtonType:NSSwitchButton];
    [self.muteCheckbox setTitle:@"Mute Output"];
    [self.muteCheckbox setTarget:self];
    [self.muteCheckbox setAction:@selector(muteToggled:)];
    [volCard addSubview:self.muteCheckbox];

    NSButton *testBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 110, 150, 28)];
    [testBtn setTitle:@"Test Alert Sound"];
    [testBtn setBezelStyle:NSRoundedBezelStyle];
    [testBtn setTarget:self];
    [testBtn setAction:@selector(playTestSound:)];
    [volCard addSubview:testBtn];

    self.soundStatusLabel = SSMakeLabel(NSMakeRect(178, 116, cardW - 194, 18), @"", 11.5, NO, th.secondaryText);
    [self.soundStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [volCard addSubview:self.soundStatusLabel];

    [root addSubview:volCard];
    y += 178.0;

    [self _updateVolumeReadout];

    __weak SSSoundPaneController *weakSelf = self;
    [be startAudioPropertyListenerWithCallback:^{
        [weakSelf _updateVolumeReadout];
    }];

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end

/* ========================================================================= */
/* 5. Network & Wi-Fi Pane (SystemConfiguration + getifaddrs + CoreWLAN)     */
/* ========================================================================= */

@interface SSNetworkPaneController ()
@property (nonatomic, strong) NSTextField *dnsServersField;
@property (nonatomic, strong) NSTextField *searchDomainsField;
@property (nonatomic, strong) NSTextField *dnsStatusLabel;
@property (nonatomic, strong) NSTextField *wifiStatusLabel;
@property (nonatomic, strong) NSTextField *wifiSSIDField;
@property (nonatomic, strong) NSSecureTextField *wifiPassField;
@end

@implementation SSNetworkPaneController

static NSArray<NSString *> *SSSplitCSVOrSpaces(NSString *raw) {
    if (!raw || raw.length == 0) return @[];
    NSCharacterSet *sep = [NSCharacterSet characterSetWithCharactersInString:@", \t\n"];
    NSMutableArray<NSString *> *out = [NSMutableArray array];
    for (NSString *tok in [raw componentsSeparatedByCharactersInSet:sep]) {
        if (tok.length > 0) [out addObject:tok];
    }
    return out;
}

- (void)applyDNS:(id)sender {
    (void)sender;
    NSArray<NSString *> *servers = SSSplitCSVOrSpaces([self.dnsServersField stringValue]);
    NSArray<NSString *> *domains = SSSplitCSVOrSpaces([self.searchDomainsField stringValue]);
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] setDNSServers:servers searchDomains:domains error:&err];
    [self.dnsStatusLabel setStringValue:ok ? @"Applied via SCDynamicStore -> /etc/resolv.conf." : (err ?: @"Failed to update DNS.")];
}

- (void)resetDNS:(id)sender {
    (void)sender;
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] resetDNSToAutomaticWithError:&err];
    if (ok) {
        [self rebuildUI];
        [self.dnsStatusLabel setStringValue:@"Reset DNS to automatic configuration."];
    } else {
        [self.dnsStatusLabel setStringValue:(err ?: @"Failed to reset DNS.")];
    }
}

- (void)scanWiFi:(id)sender {
    (void)sender;
    NSString *err = nil;
    NSArray<NSString *> *nets = [[SSBackend sharedBackend] scanWiFiSSIDs:&err];
    if (nets.count > 0) {
        [self.wifiStatusLabel setStringValue:[NSString stringWithFormat:@"Found: %@", [nets componentsJoinedByString:@", "]]];
        [self.wifiSSIDField setStringValue:nets[0]];
    } else {
        [self.wifiStatusLabel setStringValue:(err ?: @"No Wi-Fi networks found.")];
    }
}

- (void)joinWiFi:(id)sender {
    (void)sender;
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] joinWiFiSSID:[self.wifiSSIDField stringValue]
                                             password:[self.wifiPassField stringValue]
                                                error:&err];
    [self.wifiStatusLabel setStringValue:ok ? @"Connected to Wi-Fi network." : (err ?: @"Unable to join Wi-Fi.")];
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"Network & Wi-Fi"
                             subtitle:@"Active interfaces, atomic SystemConfiguration DNS, and CoreWLAN"];

    SSBackend *be = [SSBackend sharedBackend];
    NSArray<SSNetInterfaceInfo *> *ifaces = [be activeNetworkInterfaces];

    /* Active Interfaces card */
    CGFloat ifCardH = 44.0 + MAX((NSUInteger)1, ifaces.count) * 40.0;
    SSFlippedView *ifCard = SSMakeCard(NSMakeRect(24, y, cardW, ifCardH));
    [ifCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"Active Interfaces", 13.0, YES, th.primaryText)];

    if (ifaces.count == 0) {
        [ifCard addSubview:SSMakeLabel(NSMakeRect(16, 40, cardW - 32, 18), @"No active IPv4 interfaces", 12.5, NO, th.secondaryText)];
    } else {
        for (NSUInteger i = 0; i < ifaces.count; i++) {
            SSNetInterfaceInfo *ni = ifaces[i];
            NSString *val = [NSString stringWithFormat:@"%@  /  Mask %@  /  Router %@",
                             ni.ipv4Address, ni.netmask, ni.router];
            SSAddKeyValueRow(ifCard, 34.0 + i * 38.0, cardW,
                             [NSString stringWithFormat:@"%@ (%@)", ni.name, ni.active ? @"Up" : @"Down"],
                             val, (i + 1 < ifaces.count));
        }
    }
    [root addSubview:ifCard];
    y += ifCardH + 16.0;

    /* DNS Configuration card */
    SSFlippedView *dnsCard = SSMakeCard(NSMakeRect(24, y, cardW, 152));
    [dnsCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"DNS Configuration (SystemConfiguration)", 13.0, YES, th.primaryText)];

    [dnsCard addSubview:SSMakeLabel(NSMakeRect(16, 42, 120, 18), @"DNS Servers", 12.5, NO, th.primaryText)];
    self.dnsServersField = [[NSTextField alloc] initWithFrame:NSMakeRect(140, 38, cardW - 156, 24)];
    [self.dnsServersField setStringValue:[[be dnsServers] componentsJoinedByString:@", "]];
    [self.dnsServersField setAutoresizingMask:NSViewWidthSizable];
    [dnsCard addSubview:self.dnsServersField];

    [dnsCard addSubview:SSMakeLabel(NSMakeRect(16, 76, 120, 18), @"Search Domains", 12.5, NO, th.primaryText)];
    self.searchDomainsField = [[NSTextField alloc] initWithFrame:NSMakeRect(140, 72, cardW - 156, 24)];
    [self.searchDomainsField setStringValue:[[be dnsSearchDomains] componentsJoinedByString:@", "]];
    [self.searchDomainsField setAutoresizingMask:NSViewWidthSizable];
    [dnsCard addSubview:self.searchDomainsField];

    NSButton *applyDnsBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 110, 110, 28)];
    [applyDnsBtn setTitle:@"Apply DNS"];
    [applyDnsBtn setBezelStyle:NSRoundedBezelStyle];
    [applyDnsBtn setTarget:self];
    [applyDnsBtn setAction:@selector(applyDNS:)];
    [dnsCard addSubview:applyDnsBtn];

    NSButton *resetDnsBtn = [[NSButton alloc] initWithFrame:NSMakeRect(134, 110, 124, 28)];
    [resetDnsBtn setTitle:@"Reset Automatic"];
    [resetDnsBtn setBezelStyle:NSRoundedBezelStyle];
    [resetDnsBtn setTarget:self];
    [resetDnsBtn setAction:@selector(resetDNS:)];
    [dnsCard addSubview:resetDnsBtn];

    self.dnsStatusLabel = SSMakeLabel(NSMakeRect(268, 116, cardW - 284, 18), @"", 11.5, NO, th.secondaryText);
    [self.dnsStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [dnsCard addSubview:self.dnsStatusLabel];

    [root addSubview:dnsCard];
    y += 168.0;

    /* Wi-Fi (CoreWLAN) card */
    SSWiFiStatus *wifi = [be readWiFiStatus];
    SSFlippedView *wifiCard = SSMakeCard(NSMakeRect(24, y, cardW, wifi.available ? 150.0 : 80.0));
    [wifiCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"Wi-Fi (CoreWLAN)", 13.0, YES, th.primaryText)];
    self.wifiStatusLabel = SSMakeLabel(NSMakeRect(16, 38, cardW - 32, 18), wifi.statusText, 12.5, NO, th.secondaryText);
    [self.wifiStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [wifiCard addSubview:self.wifiStatusLabel];

    if (wifi.available) {
        self.wifiSSIDField = [[NSTextField alloc] initWithFrame:NSMakeRect(16, 68, 180, 24)];
        [self.wifiSSIDField setStringValue:(wifi.ssid ?: @"")];
        [wifiCard addSubview:self.wifiSSIDField];

        self.wifiPassField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(206, 68, 160, 24)];
        [wifiCard addSubview:self.wifiPassField];

        NSButton *scanBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 106, 110, 28)];
        [scanBtn setTitle:@"Scan Networks"];
        [scanBtn setBezelStyle:NSRoundedBezelStyle];
        [scanBtn setTarget:self];
        [scanBtn setAction:@selector(scanWiFi:)];
        [wifiCard addSubview:scanBtn];

        NSButton *joinBtn = [[NSButton alloc] initWithFrame:NSMakeRect(136, 106, 110, 28)];
        [joinBtn setTitle:@"Join Network"];
        [joinBtn setBezelStyle:NSRoundedBezelStyle];
        [joinBtn setTarget:self];
        [joinBtn setAction:@selector(joinWiFi:)];
        [wifiCard addSubview:joinBtn];
    }

    [root addSubview:wifiCard];
    y += (wifi.available ? 174.0 : 104.0);

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end

/* ========================================================================= */
/* 6. Keyboard & Mouse/Trackpad Pane (IOKit HID + NSGlobalDomain)            */
/* ========================================================================= */

@interface SSKeyboardMousePaneController ()
@property (nonatomic, strong) NSButton *naturalScrollCheckbox;
@property (nonatomic, strong) NSSlider *pointerSpeedSlider;
@property (nonatomic, strong) NSTextField *pointerSpeedLabel;
@property (nonatomic, strong) NSSlider *keyRepeatSlider;
@property (nonatomic, strong) NSTextField *keyRepeatLabel;
@property (nonatomic, strong) NSSlider *delayRepeatSlider;
@property (nonatomic, strong) NSTextField *delayRepeatLabel;
@end

@implementation SSKeyboardMousePaneController

- (void)naturalScrollToggled:(NSButton *)sender {
    [[SSBackend sharedBackend] setNaturalScrollingEnabled:([sender state] == NSOnState)];
}

- (void)pointerSpeedChanged:(NSSlider *)sender {
    double val = [sender doubleValue];
    [[SSBackend sharedBackend] setPointerTrackingSpeed:val];
    [self.pointerSpeedLabel setStringValue:[NSString stringWithFormat:@"%.2fx", val]];
}

- (void)keyRepeatChanged:(NSSlider *)sender {
    /* Slider 15..150 ms (lower = faster repeat) */
    int64_t ms = (int64_t)llround([sender doubleValue]);
    [[SSBackend sharedBackend] setKeyRepeatNanoseconds:ms * 1000000LL];
    [self.keyRepeatLabel setStringValue:[NSString stringWithFormat:@"%lld ms", ms]];
}

- (void)delayRepeatChanged:(NSSlider *)sender {
    int64_t ms = (int64_t)llround([sender doubleValue]);
    [[SSBackend sharedBackend] setInitialKeyRepeatNanoseconds:ms * 1000000LL];
    [self.delayRepeatLabel setStringValue:[NSString stringWithFormat:@"%lld ms", ms]];
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"Keyboard & Mouse"
                             subtitle:@"Live IOKit HID pointer tracking, scrolling, and key repeat settings"];

    SSBackend *be = [SSBackend sharedBackend];
    BOOL natScroll = [be isNaturalScrollingEnabled];
    double ptrSpeed = [be pointerTrackingSpeed];
    int64_t keyRepMs = [be keyRepeatNanoseconds] / 1000000LL;
    int64_t delayMs  = [be initialKeyRepeatNanoseconds] / 1000000LL;

    /* Mouse & Trackpad card */
    SSFlippedView *mouseCard = SSMakeCard(NSMakeRect(24, y, cardW, 134));
    [mouseCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"Mouse & Trackpad", 13.0, YES, th.primaryText)];

    self.naturalScrollCheckbox = [[NSButton alloc] initWithFrame:NSMakeRect(16, 40, cardW - 32, 22)];
    [self.naturalScrollCheckbox setButtonType:NSSwitchButton];
    [self.naturalScrollCheckbox setTitle:@"Natural Scrolling (content tracks finger movement)"];
    [self.naturalScrollCheckbox setState:(natScroll ? NSOnState : NSOffState)];
    [self.naturalScrollCheckbox setTarget:self];
    [self.naturalScrollCheckbox setAction:@selector(naturalScrollToggled:)];
    [mouseCard addSubview:self.naturalScrollCheckbox];

    [mouseCard addSubview:SSMakeLabel(NSMakeRect(16, 74, 180, 18), @"Tracking / Pointer Speed", 12.5, NO, th.primaryText)];
    self.pointerSpeedLabel = SSMakeLabel(NSMakeRect(200, 74, cardW - 216, 18),
                                         [NSString stringWithFormat:@"%.2fx", ptrSpeed], 12.5, NO, th.secondaryText);
    [self.pointerSpeedLabel setAlignment:NSTextAlignmentRight];
    [self.pointerSpeedLabel setAutoresizingMask:NSViewWidthSizable];
    [mouseCard addSubview:self.pointerSpeedLabel];

    self.pointerSpeedSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 98, cardW - 32, 24)];
    [self.pointerSpeedSlider setMinValue:0.25];
    [self.pointerSpeedSlider setMaxValue:3.0];
    [self.pointerSpeedSlider setDoubleValue:ptrSpeed];
    [self.pointerSpeedSlider setTarget:self];
    [self.pointerSpeedSlider setAction:@selector(pointerSpeedChanged:)];
    [self.pointerSpeedSlider setAutoresizingMask:NSViewWidthSizable];
    [mouseCard addSubview:self.pointerSpeedSlider];

    [root addSubview:mouseCard];
    y += 150.0;

    /* Keyboard card */
    SSFlippedView *kbCard = SSMakeCard(NSMakeRect(24, y, cardW, 166));
    [kbCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"Keyboard", 13.0, YES, th.primaryText)];

    [kbCard addSubview:SSMakeLabel(NSMakeRect(16, 42, 180, 18), @"Key Repeat Rate", 12.5, NO, th.primaryText)];
    self.keyRepeatLabel = SSMakeLabel(NSMakeRect(200, 42, cardW - 216, 18),
                                      [NSString stringWithFormat:@"%lld ms", keyRepMs], 12.5, NO, th.secondaryText);
    [self.keyRepeatLabel setAlignment:NSTextAlignmentRight];
    [self.keyRepeatLabel setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.keyRepeatLabel];

    self.keyRepeatSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 66, cardW - 32, 24)];
    [self.keyRepeatSlider setMinValue:15.0];
    [self.keyRepeatSlider setMaxValue:150.0];
    [self.keyRepeatSlider setDoubleValue:(double)keyRepMs];
    [self.keyRepeatSlider setTarget:self];
    [self.keyRepeatSlider setAction:@selector(keyRepeatChanged:)];
    [self.keyRepeatSlider setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.keyRepeatSlider];

    [kbCard addSubview:SSMakeLabel(NSMakeRect(16, 102, 180, 18), @"Delay Until Repeat", 12.5, NO, th.primaryText)];
    self.delayRepeatLabel = SSMakeLabel(NSMakeRect(200, 102, cardW - 216, 18),
                                        [NSString stringWithFormat:@"%lld ms", delayMs], 12.5, NO, th.secondaryText);
    [self.delayRepeatLabel setAlignment:NSTextAlignmentRight];
    [self.delayRepeatLabel setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.delayRepeatLabel];

    self.delayRepeatSlider = [[NSSlider alloc] initWithFrame:NSMakeRect(16, 126, cardW - 32, 24)];
    [self.delayRepeatSlider setMinValue:150.0];
    [self.delayRepeatSlider setMaxValue:1200.0];
    [self.delayRepeatSlider setDoubleValue:(double)delayMs];
    [self.delayRepeatSlider setTarget:self];
    [self.delayRepeatSlider setAction:@selector(delayRepeatChanged:)];
    [self.delayRepeatSlider setAutoresizingMask:NSViewWidthSizable];
    [kbCard addSubview:self.delayRepeatSlider];

    [root addSubview:kbCard];
    y += 190.0;

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end

/* ========================================================================= */
/* 7. Users & Login Options Pane                                             */
/* ========================================================================= */

@interface SSUsersPaneController ()
@property (nonatomic, strong) SSUserInfo *userInfo;
@property (nonatomic, strong) NSButton *autoLoginCheckbox;
@property (nonatomic, strong) NSTextField *userStatusLabel;
@property (nonatomic, strong) NSWindow *pwSheet;
@property (nonatomic, strong) NSSecureTextField *curPwField;
@property (nonatomic, strong) NSSecureTextField *updatedPwField;
@property (nonatomic, strong) NSSecureTextField *confirmPwField;
@property (nonatomic, strong) NSTextField *pwSheetErrorLabel;
@end

@implementation SSUsersPaneController

- (void)autoLoginToggled:(NSButton *)sender {
    BOOL enable = ([sender state] == NSOnState);
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] setAutoLoginUser:(enable ? self.userInfo.username : nil) error:&err];
    if (ok) {
        [self.userStatusLabel setStringValue:enable
            ? [NSString stringWithFormat:@"Automatic login enabled for %@.", self.userInfo.username]
            : @"Automatic login disabled."];
    } else {
        [sender setState:(enable ? NSOffState : NSOnState)];
        [self.userStatusLabel setStringValue:(err ?: @"Failed to update loginwindow.plist.")];
    }
}

- (void)openChangePasswordSheet:(id)sender {
    (void)sender;
    NSWindow *hostWin = [self.rootView window];
    SSTheme *th = [SSTheme currentTheme];

    NSWindow *sheet = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 380, 230)
                                                  styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                                    backing:NSBackingStoreBuffered
                                                      defer:NO];
    [sheet setTitle:@"Change Password"];
    SSFlippedView *cv = [[SSFlippedView alloc] initWithFrame:NSMakeRect(0, 0, 380, 230)];
    cv.fillColor = th.windowBackground;
    [sheet setContentView:cv];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 18, 340, 20),
                               [NSString stringWithFormat:@"Update password for %@", self.userInfo.username],
                               13.5, YES, th.primaryText)];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 52, 120, 18), @"Current Password", 12.0, NO, th.primaryText)];
    self.curPwField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(148, 48, 212, 24)];
    [cv addSubview:self.curPwField];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 88, 120, 18), @"New Password", 12.0, NO, th.primaryText)];
    self.updatedPwField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(148, 84, 212, 24)];
    [cv addSubview:self.updatedPwField];

    [cv addSubview:SSMakeLabel(NSMakeRect(20, 124, 120, 18), @"Verify Password", 12.0, NO, th.primaryText)];
    self.confirmPwField = [[NSSecureTextField alloc] initWithFrame:NSMakeRect(148, 120, 212, 24)];
    [cv addSubview:self.confirmPwField];

    self.pwSheetErrorLabel = SSMakeLabel(NSMakeRect(20, 154, 340, 18), @"", 11.5, NO, th.secondaryText);
    [cv addSubview:self.pwSheetErrorLabel];

    NSButton *cancelBtn = [[NSButton alloc] initWithFrame:NSMakeRect(172, 184, 88, 28)];
    [cancelBtn setTitle:@"Cancel"];
    [cancelBtn setBezelStyle:NSRoundedBezelStyle];
    [cancelBtn setTarget:self];
    [cancelBtn setAction:@selector(cancelPasswordSheet:)];
    [cv addSubview:cancelBtn];

    NSButton *saveBtn = [[NSButton alloc] initWithFrame:NSMakeRect(268, 184, 92, 28)];
    [saveBtn setTitle:@"Change"];
    [saveBtn setBezelStyle:NSRoundedBezelStyle];
    [saveBtn setTarget:self];
    [saveBtn setAction:@selector(commitPasswordSheet:)];
    [cv addSubview:saveBtn];

    self.pwSheet = sheet;
    if (hostWin) {
        [NSApp beginSheet:sheet modalForWindow:hostWin modalDelegate:nil didEndSelector:NULL contextInfo:NULL];
    } else {
        [sheet center];
        [sheet makeKeyAndOrderFront:nil];
    }
}

- (void)cancelPasswordSheet:(id)sender {
    (void)sender;
    if (self.pwSheet) {
        [NSApp endSheet:self.pwSheet];
        [self.pwSheet orderOut:nil];
        self.pwSheet = nil;
    }
}

- (void)commitPasswordSheet:(id)sender {
    (void)sender;
    NSString *curPw = [self.curPwField stringValue] ?: @"";
    NSString *newPw = [self.updatedPwField stringValue] ?: @"";
    NSString *cfmPw = [self.confirmPwField stringValue] ?: @"";
    if (newPw.length == 0) {
        [self.pwSheetErrorLabel setStringValue:@"New password cannot be empty."];
        return;
    }
    if (![newPw isEqualToString:cfmPw]) {
        [self.pwSheetErrorLabel setStringValue:@"New passwords do not match."];
        return;
    }
    NSString *err = nil;
    BOOL ok = [[SSBackend sharedBackend] changePasswordForUser:self.userInfo.username
                                               currentPassword:curPw
                                                   newPassword:newPw
                                                         error:&err];
    if (ok) {
        [self cancelPasswordSheet:nil];
        [self.userStatusLabel setStringValue:@"Password updated via /usr/libexec/eden-auth."];
    } else {
        [self.pwSheetErrorLabel setStringValue:(err ?: @"Password update failed.")];
    }
}

- (void)rebuildUI {
    [self clearRootSubviews];
    SSFlippedView *root = (SSFlippedView *)self.rootView;
    SSTheme *th = [SSTheme currentTheme];
    root.fillColor = th.detailBackground;

    CGFloat w = root.bounds.size.width;
    CGFloat cardW = w - 48.0;
    CGFloat y = [self addHeaderToView:root title:@"Users & Login Options"
                             subtitle:@"Account identity, password management via eden-auth, and automatic login"];

    SSBackend *be = [SSBackend sharedBackend];
    self.userInfo = [be currentUserInfo];

    /* User Profile card */
    SSFlippedView *profileCard = SSMakeCard(NSMakeRect(24, y, cardW, 198));
    SSAvatarView *avatar = [[SSAvatarView alloc] initWithFrame:NSMakeRect(16, 14, 54, 54)];
    avatar.initials = self.userInfo.initials;
    avatar.circleColor = th.accentColor;
    [profileCard addSubview:avatar];

    [profileCard addSubview:SSMakeLabel(NSMakeRect(84, 18, cardW - 100, 22),
                                        self.userInfo.fullName, 16.0, YES, th.primaryText)];
    [profileCard addSubview:SSMakeLabel(NSMakeRect(84, 42, cardW - 100, 18),
                                        [NSString stringWithFormat:@"@%@ • UID %u",
                                         self.userInfo.username, (unsigned)self.userInfo.uid],
                                        12.5, NO, th.secondaryText)];

    [profileCard addSubview:SSMakeSeparator(NSMakeRect(16, 80, cardW - 32, 1))];
    SSAddKeyValueRow(profileCard, 84,  cardW, @"Home Directory", self.userInfo.homeDirectory, YES);
    SSAddKeyValueRow(profileCard, 121, cardW, @"Login Shell",    self.userInfo.loginShell,    YES);

    NSButton *pwBtn = [[NSButton alloc] initWithFrame:NSMakeRect(16, 162, 150, 28)];
    [pwBtn setTitle:@"Change Password..."];
    [pwBtn setBezelStyle:NSRoundedBezelStyle];
    [pwBtn setTarget:self];
    [pwBtn setAction:@selector(openChangePasswordSheet:)];
    [profileCard addSubview:pwBtn];

    [root addSubview:profileCard];
    y += 214.0;

    /* Login Options card */
    BOOL autoOn = [be isAutoLoginEnabledForUser:self.userInfo.username];
    SSFlippedView *loginCard = SSMakeCard(NSMakeRect(24, y, cardW, 92));
    [loginCard addSubview:SSMakeLabel(NSMakeRect(16, 12, cardW - 32, 18), @"Login Options", 13.0, YES, th.primaryText)];

    self.autoLoginCheckbox = [[NSButton alloc] initWithFrame:NSMakeRect(16, 38, cardW - 32, 22)];
    [self.autoLoginCheckbox setButtonType:NSSwitchButton];
    [self.autoLoginCheckbox setTitle:[NSString stringWithFormat:@"Automatic Login as %@", self.userInfo.username]];
    [self.autoLoginCheckbox setState:(autoOn ? NSOnState : NSOffState)];
    [self.autoLoginCheckbox setTarget:self];
    [self.autoLoginCheckbox setAction:@selector(autoLoginToggled:)];
    [loginCard addSubview:self.autoLoginCheckbox];

    self.userStatusLabel = SSMakeLabel(NSMakeRect(16, 66, cardW - 32, 16),
                                       @"Stored in /Library/Preferences/com.apple.loginwindow.plist",
                                       11.5, NO, th.secondaryText);
    [self.userStatusLabel setAutoresizingMask:NSViewWidthSizable];
    [loginCard addSubview:self.userStatusLabel];

    [root addSubview:loginCard];
    y += 116.0;

    NSRect f = root.frame;
    f.size.height = MAX(y, 520.0);
    root.frame = f;
}

@end
