/* SPDX-License-Identifier: MPL-2.0
 * 03-doc-calayer: Unmodified stock-SDK ObjC NSDocument-style multi-window +
 * CALayer layer-backed NSView + CABasicAnimation + CATransaction commit.
 */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

@interface DocWindowController : NSWindowController
@property (nonatomic, strong) CALayer *accentLayer;
@property (nonatomic, copy) NSString *docTitle;
- (instancetype)initWithDocTitle:(NSString *)title offset:(CGPoint)pt;
@end

@implementation DocWindowController

- (instancetype)initWithDocTitle:(NSString *)title offset:(CGPoint)pt {
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(pt.x, pt.y, 360, 240)
                  styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    self = [super initWithWindow:win];
    if (self) {
        _docTitle = [title copy];
        win.title = title;
        NSView *cv = win.contentView;
        cv.wantsLayer = YES;
        cv.layer.backgroundColor = CGColorCreateGenericRGB(0.10, 0.22, 0.48, 1.0);

        CALayer *sub = [CALayer layer];
        sub.frame = CGRectMake(24, 24, 140, 80);
        sub.cornerRadius = 8.0;
        sub.opacity = 0.85f;
        sub.backgroundColor = CGColorCreateGenericRGB(0.92, 0.34, 0.22, 1.0);
        [cv.layer addSublayer:sub];
        _accentLayer = sub;
    }
    return self;
}

@end

@interface CorpusDocDelegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSMutableArray<DocWindowController *> *docs;
@end

@implementation CorpusDocDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;
    self.docs = [NSMutableArray array];

    DocWindowController *d1 = [[DocWindowController alloc] initWithDocTitle:@"Document Alpha" offset:CGPointMake(80, 140)];
    DocWindowController *d2 = [[DocWindowController alloc] initWithDocTitle:@"Document Beta" offset:CGPointMake(160, 180)];
    [self.docs addObject:d1];
    [self.docs addObject:d2];

    [CATransaction begin];
    [CATransaction setAnimationDuration:0.05];
    CABasicAnimation *anim = [CABasicAnimation animationWithKeyPath:@"opacity"];
    anim.fromValue = @(0.25);
    anim.toValue = @(1.0);
    anim.duration = 0.05;
    [d1.accentLayer addAnimation:anim forKey:@"fadeIn"];
    d1.accentLayer.opacity = 1.0f;
    d2.accentLayer.position = CGPointMake(120.0, 96.0);
    [CATransaction commit];
    [CATransaction flush];

    int winCount = (int)self.docs.count;
    int titlesOK = ([d1.window.title isEqualToString:@"Document Alpha"] &&
                    [d2.window.title isEqualToString:@"Document Beta"]) ? 1 : 0;
    int layersOK = (d1.window.contentView.wantsLayer &&
                    d1.window.contentView.layer != nil &&
                    d1.window.contentView.layer.sublayers.count >= 1 &&
                    d2.window.contentView.layer != nil &&
                    d2.window.contentView.layer.sublayers.count >= 1) ? 1 : 0;
    int animOK = (d1.accentLayer.opacity >= 0.99f &&
                  d2.accentLayer.position.x == 120.0 &&
                  d2.accentLayer.position.y == 96.0) ? 1 : 0;

    [d1.window close];
    [d2.window close];

    printf("APP_RESULT 03-doc-calayer wins=%d titles=%d layers=%d anim=%d\n",
           winCount, titlesOK, layersOK, animOK);
    fflush(stdout);

    int ok = (winCount == 2 && titlesOK && layersOK && animOK);
    exit(ok ? 0 : 1);
}

@end

int main(int argc, const char *argv[]) {
    (void)argc; (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        CorpusDocDelegate *del = [[CorpusDocDelegate alloc] init];
        app.delegate = del;
        [app run];
    }
    return 0;
}
