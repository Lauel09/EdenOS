/* SPDX-License-Identifier: MPL-2.0
 * 02-nib-autolayout: Unmodified stock-SDK ObjC AppKit + .storyboardc + Auto Layout
 * + Menu Bar + NSPasteboard roundtrip (.app bundle: CorpusNibApp.app).
 */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <stdio.h>
#include <stdlib.h>

@interface CorpusNibViewController : NSViewController
@property (nonatomic, strong) NSStackView *stack;
@property (nonatomic, strong) NSTextField *label;
@property (nonatomic, strong) NSButton *button;
@property (nonatomic, strong) NSTextField *inputField;
@property (nonatomic, assign) NSInteger clickCount;
@end

@implementation CorpusNibViewController

- (void)loadView {
    NSView *root = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 480, 320)];
    root.wantsLayer = YES;
    self.view = root;

    self.label = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
    self.label.editable = NO;
    self.label.bezeled = NO;
    self.label.drawsBackground = NO;
    self.label.stringValue = @"CorpusNibApp Ready";
    self.label.translatesAutoresizingMaskIntoConstraints = NO;

    self.button = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 180, 32)];
    self.button.title = @"Trigger Action";
    self.button.bezelStyle = NSBezelStyleRounded;
    self.button.target = self;
    self.button.action = @selector(onButtonClick:);
    self.button.translatesAutoresizingMaskIntoConstraints = NO;

    self.inputField = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 240, 24)];
    self.inputField.stringValue = @"eden-autolayout";
    self.inputField.translatesAutoresizingMaskIntoConstraints = NO;

    self.stack = [NSStackView stackViewWithViews:@[self.label, self.button, self.inputField]];
    self.stack.orientation = NSUserInterfaceLayoutOrientationVertical;
    self.stack.spacing = 12.0;
    self.stack.translatesAutoresizingMaskIntoConstraints = NO;
    [root addSubview:self.stack];

    NSArray<NSLayoutConstraint *> *constraints = @[
        [self.stack.leadingAnchor constraintEqualToAnchor:root.leadingAnchor constant:24.0],
        [self.stack.trailingAnchor constraintEqualToAnchor:root.trailingAnchor constant:-24.0],
        [self.stack.topAnchor constraintEqualToAnchor:root.topAnchor constant:24.0],
        [self.stack.bottomAnchor constraintLessThanOrEqualToAnchor:root.bottomAnchor constant:-24.0],
        [self.button.widthAnchor constraintEqualToConstant:180.0],
        [self.button.heightAnchor constraintEqualToConstant:32.0],
        [self.inputField.widthAnchor constraintEqualToConstant:240.0],
        [self.inputField.heightAnchor constraintEqualToConstant:24.0],
        [self.label.widthAnchor constraintEqualToConstant:260.0],
        [self.label.heightAnchor constraintEqualToConstant:24.0],
    ];
    for (NSLayoutConstraint *c in constraints) {
        c.active = YES;
    }
}

- (void)onButtonClick:(id)sender {
    (void)sender;
    self.clickCount += 1;
    self.label.stringValue = [NSString stringWithFormat:@"Clicked %ld", (long)self.clickCount];
}

@end

@interface CorpusNibDelegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSWindowController *wc;
@property (nonatomic, assign) int menuFired;
@end

@implementation CorpusNibDelegate

- (void)onMenuPing:(id)sender {
    (void)sender;
    self.menuFired += 1;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    NSApplication *app = [NSApplication sharedApplication];

    /* 1. Build menu bar and trigger menu item action */
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"CorpusNibApp" action:nil keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"CorpusNibApp"];
    NSMenuItem *pingItem = [[NSMenuItem alloc] initWithTitle:@"Ping"
                                                      action:@selector(onMenuPing:)
                                               keyEquivalent:@"p"];
    pingItem.target = self;
    [appMenu addItem:pingItem];
    appItem.submenu = appMenu;
    [mainMenu addItem:appItem];
    app.mainMenu = mainMenu;
    [app sendAction:pingItem.action to:pingItem.target from:pingItem];

    /* 2. Instantiate storyboard from Main.storyboardc */
    NSStoryboard *sb = [NSStoryboard storyboardWithName:@"Main" bundle:[NSBundle mainBundle]];
    id ctrl = [sb instantiateInitialController];
    int sbOK = 0;
    int alOK = 0;
    int btnOK = 0;

    if ([ctrl isKindOfClass:[NSWindowController class]]) {
        self.wc = (NSWindowController *)ctrl;
        NSWindow *win = self.wc.window;
        if (win && [self.wc.contentViewController isKindOfClass:[CorpusNibViewController class]]) {
            sbOK = 1;
            CorpusNibViewController *vc = (CorpusNibViewController *)self.wc.contentViewController;
            [win setFrame:NSMakeRect(120, 120, 480, 320) display:NO];
            [win layoutIfNeeded];
            NSRect sr = vc.stack.frame;
            NSRect br = vc.button.frame;
            NSRect fr = vc.inputField.frame;
            if (sr.size.width >= 200.0 && br.size.width >= 150.0 && fr.size.width >= 200.0) {
                alOK = 1;
            }
            [vc.button performClick:nil];
            if (vc.clickCount == 1 && [vc.label.stringValue isEqualToString:@"Clicked 1"]) {
                btnOK = 1;
            }
        }
    }

    /* 3. NSPasteboard roundtrip */
    NSPasteboard *pb = [NSPasteboard generalPasteboard];
    [pb declareTypes:@[NSPasteboardTypeString] owner:nil];
    NSString *token = @"CORPUS_APP_10_PB_TOKEN_42";
    BOOL wrote = [pb setString:token forType:NSPasteboardTypeString];
    NSString *got = [pb stringForType:NSPasteboardTypeString];
    int pbOK = (wrote && [got isEqualToString:token]) ? 1 : 0;

    printf("APP_RESULT 02-nib-autolayout sb=%d al=%d btn=%d menu=%d pb=%d\n",
           sbOK, alOK, btnOK, self.menuFired == 1 ? 1 : 0, pbOK);
    fflush(stdout);

    int ok = (sbOK && alOK && btnOK && self.menuFired == 1 && pbOK);
    exit(ok ? 0 : 1);
}

@end

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    @autoreleasepool {
        [CorpusNibViewController class];
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        CorpusNibDelegate *del = [[CorpusNibDelegate alloc] init];
        app.delegate = del;
        [app run];
    }
    return 0;
}
