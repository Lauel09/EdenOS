/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSViewController.h>
#import <AppKit/NSWindow.h>
#import <CoreAutoLayout/CoreAutoLayout.h>

@interface NSTitlebarAccessoryViewController : NSViewController {
    NSLayoutAttribute _layoutAttribute;
    CGFloat _fullScreenMinHeight;
    BOOL _automaticallyAdjustsSize;
    BOOL _hidden;
}

- (NSLayoutAttribute)layoutAttribute;
- (void)setLayoutAttribute:(NSLayoutAttribute)layoutAttribute;

- (CGFloat)fullScreenMinHeight;
- (void)setFullScreenMinHeight:(CGFloat)fullScreenMinHeight;

- (BOOL)isHidden;
- (void)setHidden:(BOOL)hidden;

- (BOOL)automaticallyAdjustsSize;
- (void)setAutomaticallyAdjustsSize:(BOOL)automaticallyAdjustsSize;

@end

@interface NSWindow (NSTitlebarAccessoryViewController)

- (NSArray *)titlebarAccessoryViewControllers;
- (void)setTitlebarAccessoryViewControllers:(NSArray *)controllers;
- (void)addTitlebarAccessoryViewController:(NSTitlebarAccessoryViewController *)childViewController;
- (void)insertTitlebarAccessoryViewController:(NSTitlebarAccessoryViewController *)childViewController
                                      atIndex:(NSInteger)index;
- (void)removeTitlebarAccessoryViewControllerAtIndex:(NSInteger)index;

@end
