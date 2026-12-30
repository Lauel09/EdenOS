/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPressureConfiguration implementation. */
#import "NSPressureConfiguration.h"
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSView.h>
#import <AppKit/NSEvent.h>
#import <objc/runtime.h>

@implementation NSPressureConfiguration

- (instancetype)init {
    return [self initWithPressureBehavior:NSPressureBehaviorPrimaryDefault];
}

- (instancetype)initWithPressureBehavior:(NSPressureBehavior)pressureBehavior {
    self = [super init];
    if (self != nil)
        _pressureBehavior = pressureBehavior;
    return self;
}

- (NSPressureBehavior)pressureBehavior {
    return _pressureBehavior;
}

- (void)set {
    /* Applying the configuration needs the active pressure event sequence. */
    // Fixed set to publish the configuration on the application and current window content view because pressure behavior otherwise had no active target.
    static char kEdenActivePressureConfigurationKey;
    NSApplication *application=[NSApplication sharedApplication];
    if(application==nil)
        return;
    objc_setAssociatedObject(application,&kEdenActivePressureConfigurationKey,self,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    NSWindow *window=[[application currentEvent] window];
    NSView *contentView=[window contentView];
    if(contentView!=nil)
        objc_setAssociatedObject(contentView,&kEdenActivePressureConfigurationKey,self,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
}

@end
