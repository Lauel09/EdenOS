/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSTextAlternatives storage and validation. */
#import <AppKit/AppKit.h>
#include <stdio.h>

#ifndef EDEN_NS_TEXT_ALTERNATIVES_H
@interface NSTextAlternatives (OraclePrivate)
@property (readonly, getter=isLowConfidence) BOOL lowConfidence;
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
        NSMutableString *primary = [NSMutableString stringWithString:@"teh"];
        NSMutableArray *alternatives =
            [NSMutableArray arrayWithObjects:@"the", @"ten", @"tech", nil];
        NSTextAlternatives *value = [[NSTextAlternatives alloc] initWithPrimaryString:primary
                                                                   alternativeStrings:alternatives];
        check([value.primaryString isEqualToString:@"teh"], "primary_string_stored");
        check(value.alternativeStrings.count == 3, "alternatives_count");
        check([value.alternativeStrings[0] isEqualToString:@"the"], "first_alternative");
        check(value.isLowConfidence, "low_confidence_default_yes");
        check(![value respondsToSelector:@selector(setLowConfidence:)], "low_confidence_readonly");

        [primary appendString:@"X"];
        [alternatives addObject:@"tech"];
        check([value.primaryString isEqualToString:@"teh"], "primary_string_snapshot_copied");
        check(value.alternativeStrings.count == 3, "alternatives_snapshot_copied");

        NSString *nilString = nil;
        NSArray<NSString *> *nilArray = nil;
        NSString *nilPrimaryReason = nil;
        @try {
            __unused NSTextAlternatives *invalid =
                [[NSTextAlternatives alloc] initWithPrimaryString:nilString
                                               alternativeStrings:@[ @"a" ]];
        } @catch (NSException *exception) {
            nilPrimaryReason = exception.reason;
            check([exception.name isEqualToString:NSInvalidArgumentException],
                  "nil_primary_raises_invalid_argument");
        }
        check([nilPrimaryReason isEqualToString:@"-[NSTextAlternatives "
                                                @"initWithPrimaryString:alternativeStrings:]: "
                                                @"must have original text"],
              "nil_primary_reason");

        NSString *nilAlternativesReason = nil;
        @try {
            __unused NSTextAlternatives *invalid =
                [[NSTextAlternatives alloc] initWithPrimaryString:@"word"
                                               alternativeStrings:nilArray];
        } @catch (NSException *exception) {
            nilAlternativesReason = exception.reason;
            check([exception.name isEqualToString:NSInvalidArgumentException],
                  "nil_alternatives_raises_invalid_argument");
        }
        check([nilAlternativesReason isEqualToString:@"-[NSTextAlternatives "
                                                     @"initWithPrimaryString:alternativeStrings:]: "
                                                     @"must have alternatives"],
              "nil_alternatives_reason");
    }
    printf("SUMMARY appkit_nstextalternatives_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
