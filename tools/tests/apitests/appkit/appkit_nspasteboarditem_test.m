/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Per-class oracle test for NSPasteboardItem data and type storage. */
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
        NSPasteboardItem *item = [[NSPasteboardItem alloc] init];
        check(item != nil && item.types.count == 0, "init_empty_types");

        BOOL setString = [item setString:@"hello" forType:@"public.utf8-plain-text"];
        check(setString && item.types.count == 1 &&
                  [item.types[0] isEqualToString:@"public.utf8-plain-text"],
              "set_string_stores_type");
        check([[item stringForType:@"public.utf8-plain-text"] isEqualToString:@"hello"],
              "string_roundtrip");

        NSData *data = [@"bytes" dataUsingEncoding:NSUTF8StringEncoding];
        BOOL setData = [item setData:data forType:@"public.data"];
        check(setData && item.types.count == 2 &&
                  [item.types[0] isEqualToString:@"public.utf8-plain-text"] &&
                  [item.types[1] isEqualToString:@"public.data"],
              "set_data_appends_type_order");
        check([[item dataForType:@"public.data"] isEqualToData:data], "data_roundtrip");

        NSDictionary *plist = @{@"k" : @"v", @"n" : @42};
        BOOL setPlist = [item setPropertyList:plist forType:@"com.app.plist"];
        check(setPlist && item.types.count == 3 && [item.types[2] isEqualToString:@"com.app.plist"],
              "set_property_list_appends_type");
        check([[item propertyListForType:@"com.app.plist"] isEqual:plist],
              "property_list_roundtrip");

        check([item stringForType:@"missing.type"] == nil &&
                  [item dataForType:@"missing.type"] == nil &&
                  [item propertyListForType:@"missing.type"] == nil,
              "missing_types_return_nil");

        check([item availableTypeFromArray:@[ @"public.utf8-plain-text" ]] == nil,
              "standalone_available_type_nil_string");
        check([item availableTypeFromArray:@[ @"public.data" ]] == nil,
              "standalone_available_type_nil_data");
        check([item availableTypeFromArray:@[]] == nil, "available_type_empty_array_nil");

        [item setString:@"world" forType:@"public.utf8-plain-text"];
        check(item.types.count == 4 && [item.types[3] isEqualToString:@"public.utf8-plain-text"],
              "duplicate_string_type_appended");
        check([[item stringForType:@"public.utf8-plain-text"] isEqualToString:@"world"],
              "duplicate_string_updates_value");

        NSData *newData = [@"more" dataUsingEncoding:NSUTF8StringEncoding];
        [item setData:newData forType:@"public.data"];
        check(item.types.count == 5 && [item.types[4] isEqualToString:@"public.data"],
              "duplicate_data_type_appended");
        check([[item dataForType:@"public.data"] isEqualToData:newData],
              "duplicate_data_updates_value");

        NSPasteboardItem *strings = [[NSPasteboardItem alloc] init];
        [strings setString:@"a" forType:@"public.utf8-plain-text"];
        [strings setString:@"b" forType:@"public.utf8-plain-text"];
        check(strings.types.count == 2 &&
                  [strings.types[0] isEqualToString:@"public.utf8-plain-text"] &&
                  [strings.types[1] isEqualToString:@"public.utf8-plain-text"] &&
                  [[strings stringForType:@"public.utf8-plain-text"] isEqualToString:@"b"],
              "repeated_string_same_type_duplicates");

        NSPasteboardItem *plists = [[NSPasteboardItem alloc] init];
        [plists setPropertyList:@{@"a" : @1} forType:@"com.app.plist"];
        [plists setPropertyList:@{@"a" : @2} forType:@"com.app.plist"];
        check(plists.types.count == 2 && [plists.types[0] isEqualToString:@"com.app.plist"] &&
                  [plists.types[1] isEqualToString:@"com.app.plist"] &&
                  [[plists propertyListForType:@"com.app.plist"] isEqual:@{
                      @"a" : @2
                  }],
              "repeated_property_list_duplicates");

        BOOL nilStringRaised = NO;
        @try {
            [item setString:nil forType:@"public.utf8-plain-text"];
        } @catch (id exception) {
            nilStringRaised = YES;
        }
        check(nilStringRaised, "nil_string_raises");

        BOOL nilPlistRaised = NO;
        @try {
            [item setPropertyList:nil forType:@"com.app.plist"];
        } @catch (id exception) {
            nilPlistRaised = YES;
        }
        check(nilPlistRaised, "nil_property_list_raises");

        BOOL nilDataRaised = NO;
        @try {
            [item setData:nil forType:@"public.data"];
        } @catch (id exception) {
            nilDataRaised = YES;
        }
        check(nilDataRaised, "nil_data_raises");
        check(![item setString:@"x" forType:nil], "nil_string_type_returns_no");

        NSPasteboardItem *other = [[NSPasteboardItem alloc] init];
        check(![item isEqual:other], "different_instances_unequal");
        check(![item respondsToSelector:@selector(copyWithZone:)], "no_copy_with_zone");
    }
    check(appkit_type_encoding_matches([NSPasteboardItem class], "NSPasteboardItem"),
          "type_encoding_matches_host");
    printf("SUMMARY appkit_nspasteboarditem_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
