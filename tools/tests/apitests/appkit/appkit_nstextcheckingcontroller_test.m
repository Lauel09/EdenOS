/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextCheckingController identity and hooks. */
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
        id client = [NSObject new];
        NSTextCheckingController *controller =
            [[NSTextCheckingController alloc] initWithClient:client];
        check(controller.client == client, "client_stored");
        check(controller.spellCheckerDocumentTag == 1, "first_document_tag_is_one");

        NSTextCheckingController *second =
            [[NSTextCheckingController alloc] initWithClient:[NSObject new]];
        check(second.spellCheckerDocumentTag == 2, "second_document_tag_is_two");

        NSArray<NSString *> *annotations = controller.validAnnotations;
        check(annotations.count == 29, "valid_annotations_count");
        check([annotations containsObject:@"NSSpellingState"], "contains_spelling_state");
        check([annotations containsObject:@"NSLink"], "contains_link");
        check([annotations containsObject:@"NSTextChecked"], "contains_text_checked");

        controller.spellCheckerDocumentTag = 99;
        check(controller.spellCheckerDocumentTag == 99, "document_tag_settable");
    }
    printf("SUMMARY appkit_nstextcheckingcontroller_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
