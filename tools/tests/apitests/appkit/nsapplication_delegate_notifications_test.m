// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
//
// nsapplication_delegate_notifications_test.m -- NSApplication must forward
// every application notification to the delegate selectors it implements,
// and its update/hide/unhide operations must post those notifications.

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int gFails = 0;
static NSMutableArray *gLog = nil;

static void check_cond(const char *name, BOOL cond) {
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        gFails++;
    }
}

@interface DelegateProbe : NSObject <NSApplicationDelegate>
@end

@implementation DelegateProbe

- (void)log:(NSString *)step {
    [gLog addObject:step];
}

- (void)applicationWillFinishLaunching:(NSNotification *)note {
    (void)note;
    [self log:@"willFinish"];
}
- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    [self log:@"didFinish"];
}
- (void)applicationWillBecomeActive:(NSNotification *)note {
    (void)note;
    [self log:@"willBecomeActive"];
}
- (void)applicationDidBecomeActive:(NSNotification *)note {
    (void)note;
    [self log:@"didBecomeActive"];
}
- (void)applicationWillResignActive:(NSNotification *)note {
    (void)note;
    [self log:@"willResignActive"];
}
- (void)applicationDidResignActive:(NSNotification *)note {
    (void)note;
    [self log:@"didResignActive"];
}
- (void)applicationWillHide:(NSNotification *)note {
    (void)note;
    [self log:@"willHide"];
}
- (void)applicationDidHide:(NSNotification *)note {
    (void)note;
    [self log:@"didHide"];
}
- (void)applicationWillUnhide:(NSNotification *)note {
    (void)note;
    [self log:@"willUnhide"];
}
- (void)applicationDidUnhide:(NSNotification *)note {
    (void)note;
    [self log:@"didUnhide"];
}
- (void)applicationWillUpdate:(NSNotification *)note {
    (void)note;
    [self log:@"willUpdate"];
}
- (void)applicationDidUpdate:(NSNotification *)note {
    (void)note;
    [self log:@"didUpdate"];
}
- (void)applicationDidChangeScreenParameters:(NSNotification *)note {
    (void)note;
    [self log:@"screenParameters"];
}
- (void)applicationDidChangeOcclusionState:(NSNotification *)note {
    (void)note;
    [self log:@"occlusionState"];
}
- (void)applicationWillTerminate:(NSNotification *)note {
    (void)note;
    [self log:@"willTerminate"];
}

@end

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        DelegateProbe *delegate = [[[DelegateProbe alloc] init] autorelease];
        gLog = [[NSMutableArray alloc] init];
        [app setDelegate:delegate];

        NSArray *names = @[
            NSApplicationWillFinishLaunchingNotification,
            NSApplicationDidFinishLaunchingNotification, NSApplicationWillBecomeActiveNotification,
            NSApplicationDidBecomeActiveNotification, NSApplicationWillResignActiveNotification,
            NSApplicationDidResignActiveNotification, NSApplicationWillHideNotification,
            NSApplicationDidHideNotification, NSApplicationWillUnhideNotification,
            NSApplicationDidUnhideNotification, NSApplicationWillUpdateNotification,
            NSApplicationDidUpdateNotification, NSApplicationDidChangeScreenParametersNotification,
            NSApplicationDidChangeOcclusionStateNotification, NSApplicationWillTerminateNotification
        ];
        NSArray *expected = @[
            @"willFinish", @"didFinish", @"willBecomeActive", @"didBecomeActive",
            @"willResignActive", @"didResignActive", @"willHide", @"didHide", @"willUnhide",
            @"didUnhide", @"willUpdate", @"didUpdate", @"screenParameters", @"occlusionState",
            @"willTerminate"
        ];
        NSArray *keys = @[
            @"willFinish", @"didFinish", @"willBecomeActive", @"didBecomeActive",
            @"willResignActive", @"didResignActive", @"willHide", @"didHide", @"willUnhide",
            @"didUnhide", @"willUpdate", @"didUpdate", @"screenParameters", @"occlusionState",
            @"willTerminate"
        ];
        for (NSUInteger i = 0; i < [names count]; i++) {
            [gLog removeAllObjects];
            [[NSNotificationCenter defaultCenter] postNotificationName:[names objectAtIndex:i]
                                                                object:app];
            NSString *actual = [gLog componentsJoinedByString:@","];
            char key[96];
            snprintf(key, sizeof(key), "delegate_%s", [[keys objectAtIndex:i] UTF8String]);
            check_cond(key, [actual isEqualToString:[expected objectAtIndex:i]]);
        }

        [gLog removeAllObjects];
        [app updateWindows];
        check_cond("updateWindows_posts_will_did",
                   [[gLog componentsJoinedByString:@","] isEqualToString:@"willUpdate,didUpdate"]);

        [gLog removeAllObjects];
        [app hide:nil];
        [app unhide:nil];
        NSMutableArray *hideEvents = [NSMutableArray array];
        for (NSString *entry in gLog) {
            if ([entry hasPrefix:@"willHide"] || [entry hasPrefix:@"didHide"] ||
                [entry hasPrefix:@"willUnhide"] || [entry hasPrefix:@"didUnhide"]) {
                [hideEvents addObject:entry];
            }
        }
        check_cond("hide_unhide_order",
                   [[hideEvents componentsJoinedByString:@","]
                       isEqualToString:@"willHide,didHide,willUnhide,didUnhide"]);
    }
    printf("FAILS=%d\n", gFails);
    printf("APPKIT-NSAPPLICATION-DELEGATE-NOTIFICATIONS-PROBE-DONE\n");
    return gFails == 0 ? 0 : 1;
}
