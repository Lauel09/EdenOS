/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSStoryboardSegue values and perform handlers. */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include "appkit_type_encoding_check.h"

#ifndef EDEN_STORYBOARD_SEGUE_HANDLERS_API
@interface NSStoryboardSegue (HostHandlers)
- (void (^)(void))performHandler;
- (void)setPerformHandler:(void (^)(void))handler;
- (void (^)(void))prepareHandler;
- (void)setPrepareHandler:(void (^)(void))handler;
@end
#endif

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        id source = [NSObject new];
        id destination = [NSObject new];
        __block int performed = 0;
        NSStoryboardSegue *segue = [NSStoryboardSegue segueWithIdentifier:@"showDetail"
                                                                   source:source
                                                              destination:destination
                                                           performHandler:^{
                                                               performed++;
                                                           }];
        check(segue != nil, "factory_non_nil");
        check([segue.identifier isEqualToString:@"showDetail"], "identifier_stored");
        check(segue.sourceController == source, "source_identity");
        check(segue.destinationController == destination, "destination_identity");
        check(segue.performHandler != nil, "perform_handler_stored");
        check(segue.prepareHandler == nil, "prepare_handler_default_nil");

        [segue perform];
        check(performed == 1, "perform_runs_handler");
        [segue perform];
        check(performed == 2, "perform_runs_handler_again");

        __block int prepared = 0;
        segue.prepareHandler = ^{
            prepared++;
        };
        check(segue.prepareHandler != nil, "prepare_handler_set");
        segue.prepareHandler();
        check(prepared == 1, "prepare_handler_callable");
        [segue perform];
        check(prepared == 1 && performed == 3, "perform_does_not_call_prepare");

        NSStoryboardSegue *plain = [[NSStoryboardSegue alloc] initWithIdentifier:@"x"
                                                                          source:source
                                                                     destination:destination];
        check(plain != nil && [plain.identifier isEqualToString:@"x"], "plain_init_identifier");
        check(plain.sourceController == source && plain.destinationController == destination,
              "plain_init_controllers");
        check(plain.performHandler == nil && plain.prepareHandler == nil,
              "plain_init_handlers_nil");
        BOOL plainPerformRaised = NO;
        @try {
            [plain perform];
        } @catch (id exception) {
            plainPerformRaised = YES;
        }
        check(plainPerformRaised, "plain_perform_raises");

        NSStoryboardSegue *cleared = [NSStoryboardSegue segueWithIdentifier:@"clear"
                                                                     source:source
                                                                destination:destination
                                                             performHandler:^{
                                                             }];
        cleared.performHandler = nil;
        check(cleared.performHandler == nil, "perform_handler_clear_nil");
        BOOL clearedPerformRaised = NO;
        @try {
            [cleared perform];
        } @catch (id exception) {
            clearedPerformRaised = YES;
        }
        check(clearedPerformRaised, "perform_without_handler_raises");

        NSStoryboardSegue *nilIdentifier =
            [[NSStoryboardSegue alloc] initWithIdentifier:nil
                                                   source:source
                                              destination:destination];
        check(nilIdentifier != nil && nilIdentifier.identifier == nil, "nil_identifier_allowed");

        BOOL nilSourceRaised = NO;
        @try {
            [[NSStoryboardSegue alloc] initWithIdentifier:@"bad"
                                                   source:nil
                                              destination:destination];
        } @catch (id exception) {
            nilSourceRaised = YES;
        }
        check(nilSourceRaised, "nil_source_raises");

        BOOL nilDestinationRaised = NO;
        @try {
            [[NSStoryboardSegue alloc] initWithIdentifier:@"bad" source:source destination:nil];
        } @catch (id exception) {
            nilDestinationRaised = YES;
        }
        check(nilDestinationRaised, "nil_destination_raises");

        BOOL nilHandlerRaised = NO;
        @try {
            [NSStoryboardSegue segueWithIdentifier:@"bad"
                                            source:source
                                       destination:destination
                                    performHandler:nil];
        } @catch (id exception) {
            nilHandlerRaised = YES;
        }
        check(nilHandlerRaised, "nil_factory_handler_raises");

        NSStoryboardSegue *same = [[NSStoryboardSegue alloc] initWithIdentifier:@"x"
                                                                         source:source
                                                                    destination:destination];
        check(![plain isEqual:same], "different_instances_unequal");
        check(![plain respondsToSelector:@selector(copyWithZone:)], "no_copy_with_zone");
    }
    check(appkit_type_encoding_matches([NSStoryboardSegue class], "NSStoryboardSegue"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nsstoryboardsegue_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
