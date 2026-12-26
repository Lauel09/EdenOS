/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Per-class oracle test for NSDictionaryControllerKeyValuePair storage and identity. */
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
        NSDictionaryController *controller = [[NSDictionaryController alloc] init];
        NSDictionaryControllerKeyValuePair *pair = [controller newObject];
        check([pair isKindOfClass:[NSDictionaryControllerKeyValuePair class]],
              "new_object_is_pair");
        check(pair.key == nil, "key_default_nil");
        check(pair.value == nil, "value_default_nil");
        check(pair.localizedKey == nil, "localized_key_default_nil");
        check(!pair.isExplicitlyIncluded, "explicitly_included_default_no");
        check(![pair respondsToSelector:@selector(setExplicitlyIncluded:)],
              "explicitly_included_readonly");

        NSMutableString *key = [NSMutableString stringWithString:@"alpha"];
        pair.key = key;
        [key appendString:@"X"];
        check([pair.key isEqualToString:@"alpha"], "key_snapshot_copied");
        check([pair.localizedKey isEqualToString:@"alpha"], "key_updates_localized_key");
        check(pair.key == pair.localizedKey, "key_and_localized_key_share_copy");

        NSMutableString *localized = [NSMutableString stringWithString:@"Beta"];
        pair.localizedKey = localized;
        [localized appendString:@"Y"];
        check([pair.localizedKey isEqualToString:@"Beta"], "localized_key_snapshot_copied");
        check([pair.key isEqualToString:@"Beta"], "localized_key_updates_key");
        check(pair.key == pair.localizedKey, "localized_key_and_key_share_copy");

        NSMutableString *value = [NSMutableString stringWithString:@"value"];
        pair.value = value;
        [value appendString:@"Z"];
        check([pair.value isEqualToString:@"value"], "value_snapshot_copied");
        check(![pair.value isKindOfClass:[NSMutableString class]], "value_copy_immutable");
        pair.value = nil;
        check(pair.value == nil, "value_nil_clears");

        NSDictionaryControllerKeyValuePair *other = [controller newObject];
        check([pair isEqual:other] == NO, "empty_pair_differs_from_set_pair");
        NSDictionaryControllerKeyValuePair *empty = [controller newObject];
        check([other isEqual:empty], "empty_pairs_equal");
        [other setKey:@"K"];
        [other setValue:@"V"];
        [pair setKey:@"K"];
        [pair setValue:@"V"];
        check([pair isEqual:other], "pairs_equal_when_fields_equal");
        [other setValue:@"W"];
        check(![pair isEqual:other], "pairs_differ_by_value");
        [other setValue:@"V"];
        [other setKey:@"J"];
        check(![pair isEqual:other], "pairs_differ_by_key");
        check(![pair isEqual:nil], "pair_not_equal_nil");
        check(![pair isEqual:@"K"], "pair_not_equal_string");
        check(pair.hash != other.hash, "pair_hash_is_identity_based");
        check([[pair description] rangeOfString:@"[key: J - value: <<null>>]"].location ==
                      NSNotFound &&
                  [[empty description] rangeOfString:@"[key: (null) - value: <<null>>]"].location !=
                      NSNotFound,
              "description_formats_empty_pair");
    }
    printf("SUMMARY appkit_nsdictionarycontrollerkeyvaluepair_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
