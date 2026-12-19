/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-L5-storyboard-gate-app.m -- Stock-SDK macOS Cocoa app for HB-L5 gate.
 *
 * Exercises:
 *   1. Compiled .storyboardc / .nib loading via NSMainStoryboardFile + NSStoryboard
 *      (MainMenu, initial NSWindowController, relationship segue -> GateViewController).
 *   2. Assets.car named color + named image lookup via CoreUI (CUICatalog) through
 *      [NSColor colorNamed:bundle:] and [NSImage imageNamed:].
 *   3. Auto Layout (NSLayoutConstraint / NSLayoutAnchor + NSStackView) solved by
 *      CoreAutoLayout (Cassowary) before display.
 *   4. Layer-backed NSView (wantsLayer = YES) with a custom CALayer sublayer
 *      rendering distinct vivid pixels to CARenderServer / SkyLightServer.
 *   5. Interactive NSButton click + NSTextField keyboard input + clean exit.
 */

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>
#include <stdlib.h>

@interface GateBadgeView : NSView
@property (nonatomic, strong) CALayer *accentSublayer;
@end

@implementation GateBadgeView
- (NSSize)intrinsicContentSize {
    return NSMakeSize(240.0, 72.0);
}
@end

@interface GateViewController : NSViewController <NSTextFieldDelegate>
@property (nonatomic, strong) GateBadgeView *badgeView;
@property (nonatomic, strong) NSImageView *assetImageView;
@property (nonatomic, strong) NSButton *actionButton;
@property (nonatomic, strong) NSTextField *inputField;
@property (nonatomic, strong) NSTextField *statusLabel;
@property (nonatomic, strong) NSStackView *stackView;
@property (nonatomic, assign) NSInteger clickCount;
@property (nonatomic, assign) BOOL reportedReady;
@property (nonatomic, assign) BOOL keySeen;
@end

@implementation GateViewController

- (void)loadView {
    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 520, 360)];
    self.view = root;
}

- (void)viewDidLoad {
    [super viewDidLoad];

    NSBundle *bundle = [NSBundle mainBundle];
    NSDictionary *info = [bundle infoDictionary];
    NSString *colorName = info[@"GateColorName"] ?: @"";
    NSString *imgName = info[@"GateImageName"] ?: @"";

    /* 1. Assets.car lookup via AppKit -> CoreUI CUICatalog */
    NSColor *assetColor = (colorName.length > 0)
        ? [NSColor colorNamed:colorName bundle:bundle]
        : nil;
    NSImage *assetImage = (imgName.length > 0)
        ? [NSImage imageNamed:imgName]
        : nil;
    NSSize imgSize = assetImage ? [assetImage size] : NSZeroSize;
    printf("GATE_ASSETS_CAR color=%d image=%d img_w=%.1f img_h=%.1f\n",
           assetColor != nil ? 1 : 0,
           assetImage != nil ? 1 : 0,
           (double)imgSize.width, (double)imgSize.height);
    fflush(stdout);

    /* 2. Layer-backed badge view with vivid CALayer + child CALayer sublayer */
    self.badgeView = [[GateBadgeView alloc] initWithFrame:NSMakeRect(0, 0, 240, 72)];
    self.badgeView.translatesAutoresizingMaskIntoConstraints = NO;
    self.badgeView.wantsLayer = YES;
    CALayer *backing = self.badgeView.layer;
    if (backing) {
        CGColorRef bg = CGColorCreateGenericRGB(0.12, 0.28, 0.78, 1.0);
        CGColorRef border = CGColorCreateGenericRGB(0.95, 0.85, 0.20, 1.0);
        backing.backgroundColor = bg;
        backing.borderColor = border;
        backing.borderWidth = 3.0;
        backing.cornerRadius = 8.0;
        CGColorRelease(bg);
        CGColorRelease(border);

        CALayer *sub = [CALayer layer];
        sub.frame = CGRectMake(14.0, 14.0, 212.0, 44.0);
        CGColorRef subBg = CGColorCreateGenericRGB(0.95, 0.22, 0.55, 1.0);
        sub.backgroundColor = subBg;
        sub.cornerRadius = 6.0;
        CGColorRelease(subBg);
        [backing addSublayer:sub];
        self.badgeView.accentSublayer = sub;
    }

    /* 3. Image view for Assets.car image */
    self.assetImageView = [[NSImageView alloc] initWithFrame:NSMakeRect(0, 0, 48, 48)];
    self.assetImageView.translatesAutoresizingMaskIntoConstraints = NO;
    if (assetImage) {
        self.assetImageView.image = assetImage;
    }

    /* 4. Interactive button */
    self.actionButton = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 180, 36)];
    self.actionButton.translatesAutoresizingMaskIntoConstraints = NO;
    self.actionButton.title = @"Click Gate";
    self.actionButton.bezelStyle = NSBezelStyleRounded;
    self.actionButton.target = self;
    self.actionButton.action = @selector(onButtonClick:);

    /* 5. Editable text field */
    self.inputField = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 240, 28)];
    self.inputField.translatesAutoresizingMaskIntoConstraints = NO;
    self.inputField.editable = YES;
    self.inputField.selectable = YES;
    self.inputField.bezeled = YES;
    self.inputField.stringValue = @"";
    self.inputField.delegate = self;

    /* 6. Status label */
    self.statusLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 280, 24)];
    self.statusLabel.translatesAutoresizingMaskIntoConstraints = NO;
    self.statusLabel.editable = NO;
    self.statusLabel.bezeled = NO;
    self.statusLabel.drawsBackground = NO;
    self.statusLabel.stringValue = @"HB-L5 Ready";

    /* 7. NSStackView + NSLayoutConstraint Auto Layout */
    self.stackView = [NSStackView stackViewWithViews:@[
        self.badgeView,
        self.actionButton,
        self.inputField,
        self.statusLabel
    ]];
    self.stackView.translatesAutoresizingMaskIntoConstraints = NO;
    self.stackView.orientation = NSUserInterfaceLayoutOrientationVertical;
    self.stackView.alignment = NSLayoutAttributeCenterX;
    self.stackView.spacing = 14.0;

    [self.view addSubview:self.stackView];
    [self.view addSubview:self.assetImageView];

    NSArray<NSLayoutConstraint *> *constraints = @[
        [self.stackView.leadingAnchor constraintEqualToAnchor:self.view.leadingAnchor constant:24.0],
        [self.stackView.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-24.0],
        [self.stackView.topAnchor constraintEqualToAnchor:self.view.topAnchor constant:24.0],
        [self.stackView.bottomAnchor constraintEqualToAnchor:self.view.bottomAnchor constant:-24.0],

        [self.badgeView.widthAnchor constraintEqualToConstant:240.0],
        [self.badgeView.heightAnchor constraintEqualToConstant:72.0],

        [self.actionButton.widthAnchor constraintEqualToConstant:180.0],
        [self.actionButton.heightAnchor constraintEqualToConstant:36.0],

        [self.inputField.widthAnchor constraintEqualToConstant:240.0],
        [self.inputField.heightAnchor constraintEqualToConstant:28.0],

        [self.statusLabel.widthAnchor constraintEqualToConstant:280.0],
        [self.statusLabel.heightAnchor constraintEqualToConstant:24.0],

        [self.assetImageView.trailingAnchor constraintEqualToAnchor:self.view.trailingAnchor constant:-16.0],
        [self.assetImageView.topAnchor constraintEqualToAnchor:self.view.topAnchor constant:16.0],
        [self.assetImageView.widthAnchor constraintEqualToConstant:48.0],
        [self.assetImageView.heightAnchor constraintEqualToConstant:48.0],
    ];
    for (NSLayoutConstraint *c in constraints) {
        c.active = YES;
    }
}

- (void)viewDidAppear {
    [super viewDidAppear];
    [self reportStateIfNeeded];
}

- (void)reportStateIfNeeded {
    if (self.reportedReady) return;
    self.reportedReady = YES;

    NSWindow *win = self.view.window;
    if (win) {
        if (win.frame.size.width < 200.0 || win.frame.size.height < 200.0) {
            [win setFrame:NSMakeRect(180.0, 180.0, 520.0, 360.0) display:NO];
        }
        [win layoutIfNeeded];
        [win displayIfNeeded];
    } else {
        [self.view layoutSubtreeIfNeeded];
    }

    NSRect sf = self.stackView.frame;
    NSRect bf = self.badgeView.frame;
    NSRect btnf = self.actionButton.frame;
    NSRect fldf = self.inputField.frame;
    NSRect imgf = self.assetImageView.frame;

    printf("GATE_STORYBOARD_LOADED vc=%s window=%d storyboard=%d\n",
           NSStringFromClass([self class]).UTF8String,
           win != nil ? 1 : 0,
           self.storyboard != nil ? 1 : 0);
    printf("GATE_AUTOLAYOUT stack=(%.1f,%.1f,%.1f,%.1f) badge=(%.1f,%.1f,%.1f,%.1f) btn=(%.1f,%.1f,%.1f,%.1f) field=(%.1f,%.1f,%.1f,%.1f) img=(%.1f,%.1f,%.1f,%.1f)\n",
           (double)sf.origin.x, (double)sf.origin.y, (double)sf.size.width, (double)sf.size.height,
           (double)bf.origin.x, (double)bf.origin.y, (double)bf.size.width, (double)bf.size.height,
           (double)btnf.origin.x, (double)btnf.origin.y, (double)btnf.size.width, (double)btnf.size.height,
           (double)fldf.origin.x, (double)fldf.origin.y, (double)fldf.size.width, (double)fldf.size.height,
           (double)imgf.origin.x, (double)imgf.origin.y, (double)imgf.size.width, (double)imgf.size.height);

    NSUInteger subCount = self.badgeView.layer ? self.badgeView.layer.sublayers.count : 0;
    printf("GATE_CALAYER wantsLayer=%d hasLayer=%d sublayers=%lu\n",
           self.badgeView.wantsLayer ? 1 : 0,
           self.badgeView.layer != nil ? 1 : 0,
           (unsigned long)subCount);

    if (win) {
        NSRect wf = win.frame;
        NSRect btnInWin = [self.actionButton convertRect:self.actionButton.bounds toView:nil];
        NSRect fldInWin = [self.inputField convertRect:self.inputField.bounds toView:nil];
        double btnScreenX = wf.origin.x + btnInWin.origin.x + btnInWin.size.width * 0.5;
        double btnScreenY = wf.origin.y + btnInWin.origin.y + btnInWin.size.height * 0.5;
        double fldScreenX = wf.origin.x + fldInWin.origin.x + fldInWin.size.width * 0.5;
        double fldScreenY = wf.origin.y + fldInWin.origin.y + fldInWin.size.height * 0.5;
        printf("GATE_WIN_FRAME x=%.1f y=%.1f w=%.1f h=%.1f\n",
               (double)wf.origin.x, (double)wf.origin.y, (double)wf.size.width, (double)wf.size.height);
        printf("GATE_CLICK_TARGET x=%.1f y=%.1f\n", btnScreenX, btnScreenY);
        printf("GATE_FIELD_TARGET x=%.1f y=%.1f\n", fldScreenX, fldScreenY);
    }
    fflush(stdout);

    if (getenv("GATE_HOST_SELF_TEST")) {
        [self.actionButton performClick:nil];
        self.inputField.stringValue = @"eden";
        printf("GATE_TEXT value=%s\n", self.inputField.stringValue.UTF8String);
        printf("GATE_CLEAN_EXIT rc=0\n");
        fflush(stdout);
        exit(0);
    }
    [self performSelector:@selector(emitRunLoopReady) withObject:nil afterDelay:0.25];
}

- (void)emitRunLoopReady {
    printf("GATE_RUNLOOP_READY\n");
    fflush(stdout);
}

- (void)finishGuestApp {
    [NSApp terminate:nil];
}

- (void)onButtonClick:(id)sender {
    (void)sender;
    self.clickCount += 1;
    self.statusLabel.stringValue = [NSString stringWithFormat:@"Clicks: %ld", (long)self.clickCount];
    printf("GATE_CLICK count=%ld\n", (long)self.clickCount);
    fflush(stdout);
    [self checkGuestCompletion];
}

- (void)controlTextDidChange:(NSNotification *)obj {
    (void)obj;
    NSString *val = self.inputField.stringValue ?: @"";
    if (val.length > 0) {
        self.keySeen = YES;
        printf("GATE_TEXT value=%s\n", val.UTF8String);
        fflush(stdout);
        [self checkGuestCompletion];
    }
}

- (void)keyDown:(NSEvent *)event {
    NSString *chars = [event characters] ?: @"";
    if (chars.length > 0) {
        self.keySeen = YES;
        NSString *cur = self.inputField.stringValue ?: @"";
        self.inputField.stringValue = [cur stringByAppendingString:chars];
        printf("GATE_TEXT value=%s\n", self.inputField.stringValue.UTF8String);
        fflush(stdout);
        [self checkGuestCompletion];
    }
}

- (void)checkGuestCompletion {
    if (getenv("GATE_HOST_SELF_TEST")) return;
    if (self.clickCount >= 1 && self.keySeen) {
        printf("GATE_CLEAN_EXIT rc=0\n");
        fflush(stdout);
        [self performSelector:@selector(finishGuestApp) withObject:nil afterDelay:0.2];
    }
}

@end

@interface GateAppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation GateAppDelegate
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    /* Ensure report fires even if viewDidAppear was not called by a host/guest path */
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.35 * NSEC_PER_SEC)),
                   dispatch_get_main_queue(), ^{
        for (NSWindow *w in [NSApp windows]) {
            NSViewController *vc = w.contentViewController;
            if ([vc isKindOfClass:[GateViewController class]]) {
                [(GateViewController *)vc reportStateIfNeeded];
            }
        }
        printf("GATE_RUNLOOP_READY\n");
        fflush(stdout);
    });
}
@end

int main(int argc, const char *argv[]) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    @autoreleasepool {
        [NSApplication sharedApplication];
        static GateAppDelegate *del = nil;
        del = [[GateAppDelegate alloc] init];
        [NSApp setDelegate:del];
    }
    return NSApplicationMain(argc, argv);
}
