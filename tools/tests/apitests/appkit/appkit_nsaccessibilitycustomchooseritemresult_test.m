/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSAccessibilityCustomChooserItemResult. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_ITEM_RESULT_H
/* The host SDK omits these declarations, but the framework class exists. */
@interface NSAccessibilityCustomChooserItemResult : NSObject
- (instancetype)initWithTargetElement:(nullable id)targetElement
                          targetRange:(nullable NSValue *)targetRange;
@property (nullable, weak) id targetElement;
@property (nullable, strong) NSValue *targetRange;
@property (nullable, copy) NSString *descriptionOverride;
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
        id element = [NSObject new];
        NSValue *range = [NSValue valueWithRange:NSMakeRange(2, 3)];
        NSAccessibilityCustomChooserItemResult *result =
            [[NSAccessibilityCustomChooserItemResult alloc] initWithTargetElement:element
                                                                      targetRange:range];
        check(result != nil, "created");
        check(result.targetElement == element, "target_stored");
        check(result.targetRange == range, "target_range_stored");
        check(result.descriptionOverride == nil, "description_default_nil");

        result.descriptionOverride = @"Custom";
        check([result.descriptionOverride isEqualToString:@"Custom"], "description_set");

        NSMutableString *mutableDescription = [NSMutableString stringWithString:@"A"];
        result.descriptionOverride = mutableDescription;
        [mutableDescription appendString:@"B"];
        check([result.descriptionOverride isEqualToString:@"A"], "description_snapshot_copied");

        NSValue *newRange = [NSValue valueWithRange:NSMakeRange(4, 1)];
        result.targetRange = newRange;
        check(result.targetRange == newRange, "target_range_replaced");

        result.descriptionOverride = nil;
        check(result.descriptionOverride == nil, "description_cleared");

        check([result isKindOfClass:[NSObject class]], "is_nsobject");
    }
    printf("SUMMARY appkit_nsaccessibilitycustomchooseritemresult_test "
           "fails=%d\n",
           g_fails);
    return g_fails == 0 ? 0 : 1;
}
