/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_transmission_2_test.m -- Differential parity probe for APP-TRANSMISSION-2:
 *   1. NSImage lockFocus / unlockFocus and NSCachedImageRep initWithSize:depth:separate:alpha:
 *      (must not throw unrecognized selector -[NSWindow platformWindow]).
 *   2. +[NSRunningApplication runningApplicationsWithBundleIdentifier:]
 *      (nil throws NSInternalInconsistencyException; empty/unknown -> empty
 *       NSArray; self bundle ID match).
 *
 * Compiles cleanly against stock macOS SDK and runs identically on host macOS
 * and EdenOS arm64 HVF via diff-oracle.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>

static int gFails = 0;

static void check_bool(const char *name, int cond) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        printf("FAIL: %s\n", name);
        gFails++;
    }
}

static void check_double_eq(const char *name, double got, double want) {
    int ok = fabs(got - want) < 1e-6;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        printf("FAIL: %s got=%.4f want=%.4f\n", name, got, want);
        gFails++;
    }
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. NSImage lockFocus / unlockFocus (backed by NSCachedImageRep on EdenOS) */
    BOOL lockThrew = NO;
    NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(32.0, 24.0)];
    check_bool("nsimage_alloc", img != nil);
    @try {
        [img lockFocus];
        [[NSColor redColor] setFill];
        NSRectFill(NSMakeRect(0.0, 0.0, 32.0, 24.0));
        [img unlockFocus];
    } @catch (NSException *ex) {
        lockThrew = YES;
        printf("FAIL: lockFocus threw %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
    check_bool("nsimage_lockfocus_no_exception", !lockThrew);
    check_double_eq("nsimage_size_w", (double)[img size].width, 32.0);
    check_double_eq("nsimage_size_h", (double)[img size].height, 24.0);
    check_bool("nsimage_has_reps_after_lockfocus", [[img representations] count] > 0);

    /* Second lockFocus/unlockFocus cycle (reuses/refreshes cache) */
    BOOL lockThrew2 = NO;
    @try {
        [img lockFocus];
        [[NSColor blueColor] setFill];
        NSRectFill(NSMakeRect(4.0, 4.0, 16.0, 12.0));
        [img unlockFocus];
    } @catch (NSException *ex) {
        lockThrew2 = YES;
        printf("FAIL: second lockFocus threw %s: %s\n", [[ex name] UTF8String],
               [[ex reason] UTF8String]);
    }
    check_bool("nsimage_lockfocus_second_cycle_no_exception", !lockThrew2);
    [img release];

    /* Direct NSCachedImageRep initWithSize:depth:separate:alpha: */
    BOOL repThrew = NO;
    NSCachedImageRep *rep = nil;
    @try {
        rep = [[NSCachedImageRep alloc] initWithSize:NSMakeSize(16.0, 16.0)
                                               depth:0
                                            separate:YES
                                               alpha:YES];
    } @catch (NSException *ex) {
        repThrew = YES;
        printf("FAIL: NSCachedImageRep init threw %s: %s\n", [[ex name] UTF8String],
               [[ex reason] UTF8String]);
    }
    check_bool("cached_image_rep_no_exception", !repThrew);
    check_bool("cached_image_rep_nonnull", rep != nil);
    check_double_eq("cached_image_rep_rect_w", (double)[rep rect].size.width, 16.0);
    check_double_eq("cached_image_rep_rect_h", (double)[rep rect].size.height, 16.0);
    [rep release];

    /* 2. +[NSRunningApplication runningApplicationsWithBundleIdentifier:] */
    check_bool("running_app_responds_bundle_id",
               [NSRunningApplication
                   respondsToSelector:@selector(runningApplicationsWithBundleIdentifier:)]);

    BOOL nilThrewInconsistency = NO;
    @try {
        NSString *nilBid = nil;
        (void)[NSRunningApplication runningApplicationsWithBundleIdentifier:nilBid];
    } @catch (NSException *ex) {
        nilThrewInconsistency = [[ex name] isEqualToString:NSInternalInconsistencyException];
    }
    check_bool("running_app_nil_throws_inconsistency", nilThrewInconsistency);

    NSArray *emptyRes = nil;
    NSArray *unknownRes = nil;
    BOOL runAppThrew = NO;
    @try {
        emptyRes = [NSRunningApplication runningApplicationsWithBundleIdentifier:@""];
        unknownRes = [NSRunningApplication
            runningApplicationsWithBundleIdentifier:@"org.edenos.nonexistent.bundle.id.probe"];
    } @catch (NSException *ex) {
        runAppThrew = YES;
        printf("FAIL: runningApplicationsWithBundleIdentifier threw %s: %s\n",
               [[ex name] UTF8String], [[ex reason] UTF8String]);
    }
    check_bool("running_app_no_exception", !runAppThrew);
    check_bool("running_app_empty_is_array", [emptyRes isKindOfClass:[NSArray class]]);
    check_bool("running_app_empty_count0", [emptyRes count] == 0);
    check_bool("running_app_unknown_is_array", [unknownRes isKindOfClass:[NSArray class]]);
    check_bool("running_app_unknown_count0", [unknownRes count] == 0);

    NSRunningApplication *cur = [NSRunningApplication currentApplication];
    check_bool("running_app_current_nonnull", cur != nil);
    check_bool("running_app_current_pid_positive", [cur processIdentifier] > 0);

    NSString *curBid = [cur bundleIdentifier];
    if (curBid != nil && [curBid length] > 0) {
        NSArray *selfMatches =
            [NSRunningApplication runningApplicationsWithBundleIdentifier:curBid];
        BOOL foundSelf = NO;
        for (NSRunningApplication *app in selfMatches) {
            if ([app processIdentifier] == [cur processIdentifier]) {
                foundSelf = YES;
                break;
            }
        }
        check_bool("running_app_self_lookup_found", foundSelf);
    } else {
        check_bool("running_app_self_lookup_found", YES);
    }

    printf("FAILS=%d\n", gFails);
    printf("APP-TRANSMISSION-2-PROBE-DONE\n");

    [pool release];
    return gFails ? 1 : 0;
}
