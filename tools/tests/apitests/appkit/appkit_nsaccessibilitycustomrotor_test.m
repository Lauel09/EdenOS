/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSAccessibilityCustomRotor configuration. */
#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    @autoreleasepool {
        id delegate = [NSObject new];
        NSAccessibilityCustomRotor *labeled =
            [[NSAccessibilityCustomRotor alloc] initWithLabel:@"Bookmarks"
                                           itemSearchDelegate:(id)delegate];
        check([labeled.label isEqualToString:@"Bookmarks"], "label_stored");
        check(labeled.type == NSAccessibilityCustomRotorTypeCustom, "label_init_custom_type");
        check(labeled.itemSearchDelegate == delegate, "search_delegate_stored");

        NSAccessibilityCustomRotor *typed = [[NSAccessibilityCustomRotor alloc]
             initWithRotorType:NSAccessibilityCustomRotorTypeHeading
            itemSearchDelegate:nil];
        check(typed.type == NSAccessibilityCustomRotorTypeHeading, "type_init_stores_type");
        check([typed.label isEqualToString:@"Heading"], "type_init_default_label");

        NSAccessibilityCustomRotor *bare = [[NSAccessibilityCustomRotor alloc] init];
        check(bare.type == NSAccessibilityCustomRotorTypeCustom, "bare_init_custom_type");
        check([bare.label isEqualToString:@"Custom"], "bare_init_default_label");

        NSAccessibilityCustomRotor *unknown =
            [[NSAccessibilityCustomRotor alloc] initWithRotorType:(NSAccessibilityCustomRotorType)99
                                               itemSearchDelegate:nil];
        check(unknown.label == nil, "unknown_type_label_nil");

        check(NSAccessibilityCustomRotorTypeCustom == 0 && NSAccessibilityCustomRotorTypeAny == 1 &&
                  NSAccessibilityCustomRotorTypeHeading == 4 &&
                  NSAccessibilityCustomRotorTypeHeadingLevel1 == 5 &&
                  NSAccessibilityCustomRotorTypeLink == 14 &&
                  NSAccessibilityCustomRotorTypeVisitedLink == 20,
              "rotor_type_enum_values");

        labeled.type = NSAccessibilityCustomRotorTypeLink;
        check(labeled.type == NSAccessibilityCustomRotorTypeLink, "type_set");

        NSMutableString *mutableLabel = [NSMutableString stringWithString:@"X"];
        labeled.label = mutableLabel;
        [mutableLabel appendString:@"Y"];
        check([labeled.label isEqualToString:@"X"], "label_snapshot_copied");
        NSString *nilString = nil;
        labeled.label = nilString;
        check(labeled.label == nil, "nil_label_stays_nil");

        id loadingDelegate = [NSObject new];
        labeled.itemLoadingDelegate = (id)loadingDelegate;
        check(labeled.itemLoadingDelegate == loadingDelegate, "loading_delegate_stored");
    }
    printf("SUMMARY appkit_nsaccessibilitycustomrotor_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
