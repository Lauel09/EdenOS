/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSTrackingArea options, storage and copying. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        NSObject *owner = [[NSObject alloc] init];
        NSMutableDictionary *info = [NSMutableDictionary dictionaryWithObject:@"v" forKey:@"k"];
        NSTrackingAreaOptions options =
            NSTrackingMouseEnteredAndExited | NSTrackingActiveInKeyWindow;
        NSTrackingArea *area = [[NSTrackingArea alloc] initWithRect:CGRectMake(1, 2, 30, 40)
                                                            options:options
                                                              owner:owner
                                                           userInfo:info];
        check(area != nil, "init_non_nil");
        check([area isKindOfClass:[NSTrackingArea class]], "init_class");
        check(CGRectEqualToRect(area.rect, CGRectMake(1, 2, 30, 40)), "rect_stored");
        check(area.options == options, "options_stored");
        check(area.owner == owner, "owner_stored");
        check(area.userInfo == info, "user_info_same_pointer");
        [info setObject:@"w" forKey:@"k2"];
        check(area.userInfo.count == 2, "user_info_mutable_visible");

        NSTrackingArea *copy = [area copy];
        check(copy != area, "copy_distinct");
        check(![copy isEqual:area], "copy_not_equal_identity");
        check(CGRectEqualToRect(copy.rect, area.rect), "copy_rect");
        check(copy.options == area.options, "copy_options");
        check(copy.owner == area.owner, "copy_owner");
        check(copy.userInfo != info && [copy.userInfo isEqualToDictionary:info],
              "copy_user_info_snapshot");
        [info setObject:@"z" forKey:@"k3"];
        check(area.userInfo.count == 3 && copy.userInfo.count == 2, "copy_user_info_independent");

        NSTrackingArea *sameValues = [[NSTrackingArea alloc] initWithRect:CGRectMake(1, 2, 30, 40)
                                                                  options:options
                                                                    owner:owner
                                                                 userInfo:info];
        check(![sameValues isEqual:area], "equal_values_not_equal_identity");

        BOOL missingTypeRaised = NO;
        @try {
            (void)[[NSTrackingArea alloc] initWithRect:CGRectZero
                                               options:NSTrackingActiveInKeyWindow
                                                 owner:owner
                                              userInfo:nil];
        } @catch (NSException *exception) {
            missingTypeRaised = [exception.name isEqualToString:NSInvalidArgumentException];
        }
        check(missingTypeRaised, "missing_type_raises");

        BOOL missingActiveRaised = NO;
        @try {
            (void)[[NSTrackingArea alloc] initWithRect:CGRectZero
                                               options:NSTrackingMouseMoved
                                                 owner:owner
                                              userInfo:nil];
        } @catch (NSException *exception) {
            missingActiveRaised = [exception.name isEqualToString:NSInvalidArgumentException];
        }
        check(missingActiveRaised, "missing_active_raises");

        NSTrackingArea *combined = [[NSTrackingArea alloc]
            initWithRect:CGRectZero
                 options:NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved |
                         NSTrackingActiveInKeyWindow | NSTrackingActiveAlways
                   owner:owner
                userInfo:nil];
        check(combined != nil && combined.userInfo == nil, "multiple_types_and_actives_allowed");

        NSTrackingArea *nilOwner =
            [[NSTrackingArea alloc] initWithRect:CGRectZero
                                         options:NSTrackingCursorUpdate | NSTrackingActiveAlways
                                           owner:nil
                                        userInfo:nil];
        check(nilOwner != nil && nilOwner.owner == nil, "nil_owner_allowed");

        NSTrackingArea *weakArea = nil;
        __weak id weakOwner = nil;
        @autoreleasepool {
            NSObject *localOwner = [[NSObject alloc] init];
            weakOwner = localOwner;
            weakArea =
                [[NSTrackingArea alloc] initWithRect:CGRectZero
                                             options:NSTrackingMouseMoved | NSTrackingActiveAlways
                                               owner:localOwner
                                            userInfo:nil];
            check(weakArea.owner == localOwner, "owner_live_in_scope");
        }
        check(weakOwner == nil, "owner_deallocated");
        check(weakArea.owner == nil, "owner_weak_zeroed");
    }
    check(appkit_type_encoding_matches([NSTrackingArea class], "NSTrackingArea"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nstrackingarea_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
