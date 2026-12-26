/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSAccessibilityCustomRotorItemResult values. */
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
        id<NSSecureCoding> token = (id<NSSecureCoding>)@"token";
        NSAccessibilityCustomRotorItemResult *tokenResult =
            [[NSAccessibilityCustomRotorItemResult alloc] initWithItemLoadingToken:token
                                                                       customLabel:@"Heading 1"];
        check(tokenResult.itemLoadingToken == token, "token_stored");
        check([tokenResult.customLabel isEqualToString:@"Heading 1"], "custom_label_stored");
        check(tokenResult.targetElement == nil, "token_target_nil");
        check(tokenResult.targetRange.location == NSNotFound && tokenResult.targetRange.length == 0,
              "token_default_range");

        id element = [NSObject new];
        NSAccessibilityCustomRotorItemResult *elementResult =
            [[NSAccessibilityCustomRotorItemResult alloc] initWithTargetElement:(id)element];
        check(elementResult.targetElement == element, "target_stored");
        check(elementResult.targetRange.location == NSNotFound &&
                  elementResult.targetRange.length == 0,
              "element_default_range");

        tokenResult.targetRange = NSMakeRange(5, 10);
        check(tokenResult.targetRange.location == 5 && tokenResult.targetRange.length == 10,
              "target_range_set");

        NSMutableString *mutableLabel = [NSMutableString stringWithString:@"A"];
        elementResult.customLabel = mutableLabel;
        [mutableLabel appendString:@"B"];
        check([elementResult.customLabel isEqualToString:@"A"], "custom_label_snapshot_copied");

        elementResult.customLabel = @"Changed";
        check([elementResult.customLabel isEqualToString:@"Changed"], "custom_label_set");
        check(elementResult.itemLoadingToken == nil, "element_token_nil");
        check([elementResult isKindOfClass:[NSObject class]], "is_nsobject");
    }
    printf("SUMMARY appkit_nsaccessibilitycustomrotoritemresult_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
