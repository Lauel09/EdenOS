/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSTitlebarAccessoryViewController.h>
#import <objc/runtime.h>

@implementation NSTitlebarAccessoryViewController

- (instancetype)initWithNibName:(NSString *)nibNameOrNil bundle:(NSBundle *)nibBundleOrNil {
    self = [super initWithNibName:nibNameOrNil bundle:nibBundleOrNil];
    if (self) {
        _layoutAttribute = NSLayoutAttributeBottom;
        _fullScreenMinHeight = 0.0;
        _automaticallyAdjustsSize = YES;
        _hidden = NO;
    }
    return self;
}

- (id)init {
    return [self initWithNibName:nil bundle:nil];
}

- (NSLayoutAttribute)layoutAttribute {
    return _layoutAttribute;
}

- (void)setLayoutAttribute:(NSLayoutAttribute)layoutAttribute {
    _layoutAttribute = layoutAttribute;
}

- (CGFloat)fullScreenMinHeight {
    return _fullScreenMinHeight;
}

- (void)setFullScreenMinHeight:(CGFloat)fullScreenMinHeight {
    _fullScreenMinHeight = fullScreenMinHeight;
}

- (BOOL)isHidden {
    return _hidden;
}

- (void)setHidden:(BOOL)hidden {
    _hidden = hidden;
}

- (BOOL)automaticallyAdjustsSize {
    return _automaticallyAdjustsSize;
}

- (void)setAutomaticallyAdjustsSize:(BOOL)automaticallyAdjustsSize {
    _automaticallyAdjustsSize = automaticallyAdjustsSize;
}

- (void)viewWillAppear {
    [super viewWillAppear];
}

- (void)viewDidAppear {
    [super viewDidAppear];
}

@end

static const void *kEdenTitlebarAccessoryControllersKey = &kEdenTitlebarAccessoryControllersKey;

@implementation NSWindow (NSTitlebarAccessoryViewController)

- (NSMutableArray *)_edenTitlebarAccessoryViewControllersMutable {
    NSMutableArray *arr = objc_getAssociatedObject(self, kEdenTitlebarAccessoryControllersKey);
    if (arr == nil) {
        arr = [NSMutableArray array];
        objc_setAssociatedObject(self, kEdenTitlebarAccessoryControllersKey, arr,
                                 OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return arr;
}

- (NSArray *)titlebarAccessoryViewControllers {
    NSMutableArray *arr = objc_getAssociatedObject(self, kEdenTitlebarAccessoryControllersKey);
    return arr ? [NSArray arrayWithArray:arr] : [NSArray array];
}

- (void)setTitlebarAccessoryViewControllers:(NSArray *)controllers {
    NSMutableArray *arr = [NSMutableArray array];
    if (controllers != nil) {
        [arr addObjectsFromArray:controllers];
    }
    objc_setAssociatedObject(self, kEdenTitlebarAccessoryControllersKey, arr,
                             OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

- (void)addTitlebarAccessoryViewController:(NSTitlebarAccessoryViewController *)childViewController {
    if (childViewController == nil) {
        return;
    }
    [[self _edenTitlebarAccessoryViewControllersMutable] addObject:childViewController];
}

- (void)insertTitlebarAccessoryViewController:(NSTitlebarAccessoryViewController *)childViewController
                                      atIndex:(NSInteger)index {
    if (childViewController == nil) {
        return;
    }
    NSMutableArray *arr = [self _edenTitlebarAccessoryViewControllersMutable];
    if (index < 0 || (NSUInteger)index > [arr count]) {
        return;
    }
    [arr insertObject:childViewController atIndex:(NSUInteger)index];
}

- (void)removeTitlebarAccessoryViewControllerAtIndex:(NSInteger)index {
    NSMutableArray *arr = objc_getAssociatedObject(self, kEdenTitlebarAccessoryControllersKey);
    if (arr == nil || index < 0 || (NSUInteger)index >= [arr count]) {
        return;
    }
    [arr removeObjectAtIndex:(NSUInteger)index];
}

@end
