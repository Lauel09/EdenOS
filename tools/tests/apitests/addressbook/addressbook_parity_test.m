/* SPDX-License-Identifier: MPL-2.0 */
#import <AddressBook/AddressBook.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int gChecks = 0;
static int gFails = 0;

static void check_int(const char *key, long val, long expected) {
    gChecks++;
    printf("CHECK %s: %ld\n", key, val);
    if (val != expected) {
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", key, val, expected);
        gFails++;
    }
}

static void check_str(const char *key, NSString *val, NSString *expected) {
    gChecks++;
    const char *s = val ? [val UTF8String] : "(null)";
    printf("CHECK %s: %s\n", key, s);
    if (val == nil || ![val isEqualToString:expected]) {
        fprintf(stderr, "FAIL %s: got=%s expected=%s\n", key, s, [expected UTF8String]);
        gFails++;
    }
}

static void check_bool(const char *key, BOOL val, BOOL expected) {
    check_int(key, val ? 1L : 0L, expected ? 1L : 0L);
}

int main(void) {
    @autoreleasepool {
        /* 1. Constants & enum ABI parity (matches host macOS identically) */
        check_str("const_uid", kABUIDProperty, @"UID");
        check_str("const_first", kABFirstNameProperty, @"First");
        check_str("const_last", kABLastNameProperty, @"Last");
        check_str("const_middle", kABMiddleNameProperty, @"Middle");
        check_str("const_org", kABOrganizationProperty, @"Organization");
        check_str("const_job", kABJobTitleProperty, @"JobTitle");
        check_str("const_nick", kABNicknameProperty, @"Nickname");
        check_str("const_note", kABNoteProperty, @"Note");
        check_str("const_email", kABEmailProperty, @"Email");
        check_str("const_phone", kABPhoneProperty, @"Phone");
        check_str("const_addr", kABAddressProperty, @"Address");
        check_str("const_flags", kABPersonFlags, @"ABPersonFlags");
        check_str("const_group_name", kABGroupNameProperty, @"GroupName");
        check_str("const_work", kABWorkLabel, @"_$!<Work>!$_");
        check_str("const_home", kABHomeLabel, @"_$!<Home>!$_");
        check_str("const_other", kABOtherLabel, @"_$!<Other>!$_");
        check_str("const_email_work", kABEmailWorkLabel, @"_$!<Work>!$_");
        check_str("const_email_home", kABEmailHomeLabel, @"_$!<Home>!$_");
        check_str("const_phone_work", kABPhoneWorkLabel, @"_$!<Work>!$_");
        check_str("const_phone_home", kABPhoneHomeLabel, @"_$!<Home>!$_");
        check_str("const_phone_mobile", kABPhoneMobileLabel, @"_$!<Mobile>!$_");
        check_str("const_phone_main", kABPhoneMainLabel, @"_$!<Main>!$_");
        check_str("const_db_changed", kABDatabaseChangedNotification,
                  @"ABDatabaseChangedNotification");
        check_str("const_db_ext", kABDatabaseChangedExternallyNotification,
                  @"ABDatabaseChangedExternallyNotification");

        check_int("enum_multi_mask", kABMultiValueMask, 0x100);
        check_int("enum_err_prop", kABErrorInProperty, 0);
        check_int("enum_str_prop", kABStringProperty, 1);
        check_int("enum_int_prop", kABIntegerProperty, 2);
        check_int("enum_multi_str", kABMultiStringProperty, 0x101);
        check_int("enum_multi_dict", kABMultiDictionaryProperty, 0x106);
        check_int("enum_show_person", kABShowAsPerson, 0);
        check_int("enum_show_company", kABShowAsCompany, 1);
        check_int("enum_first_first", kABFirstNameFirst, 32);
        check_int("enum_last_first", kABLastNameFirst, 16);
        check_int("enum_cmp_eq", kABEqual, 0);
        check_int("enum_cmp_ci", kABEqualCaseInsensitive, 6);
        check_int("enum_cmp_contains_ci", kABContainsSubStringCaseInsensitive, 8);
        check_int("enum_cmp_prefix_ci", kABPrefixMatchCaseInsensitive, 10);
        check_int("enum_conj_and", kABSearchAnd, 0);
        check_int("enum_conj_or", kABSearchOr, 1);

        /* 2. Class hierarchy */
        check_bool("hier_person", [[ABPerson superclass] isEqual:[ABRecord class]], YES);
        check_bool("hier_group", [[ABGroup superclass] isEqual:[ABRecord class]], YES);
        check_bool("hier_mut_mv", [[ABMutableMultiValue superclass] isEqual:[ABMultiValue class]],
                   YES);

        /* 3. ABMultiValue & ABMutableMultiValue full CRUD (TCC-free on macOS) */
        ABMutableMultiValue *mv = [[ABMutableMultiValue alloc] init];
        check_int("mv_init_count", (long)[mv count], 0);
        check_int("mv_init_type", (long)[mv propertyType], kABErrorInProperty);
        check_bool("mv_init_prim_nil", [mv primaryIdentifier] == nil, YES);

        NSString *id1 = [mv addValue:@"ada@work.example" withLabel:kABEmailWorkLabel];
        NSString *id2 = [mv addValue:@"ada@home.example" withLabel:kABEmailHomeLabel];
        NSString *id0 = [mv insertValue:@"ada@other.example" withLabel:kABOtherLabel atIndex:0];
        check_int("mv_add_count", (long)[mv count], 3);
        check_int("mv_add_type", (long)[mv propertyType], kABMultiStringProperty);
        check_bool("mv_prim_is_first_added", [[mv primaryIdentifier] isEqualToString:id1], YES);
        check_int("mv_idx_id0", (long)[mv indexForIdentifier:id0], 0);
        check_int("mv_idx_id1", (long)[mv indexForIdentifier:id1], 1);
        check_int("mv_idx_id2", (long)[mv indexForIdentifier:id2], 2);
        check_bool("mv_idx_missing", [mv indexForIdentifier:@"nonexistent"] == NSNotFound, YES);
        check_str("mv_val_0", [mv valueAtIndex:0], @"ada@other.example");
        check_str("mv_lbl_1", [mv labelAtIndex:1], kABEmailWorkLabel);
        check_bool("mv_id_2_match", [[mv identifierAtIndex:2] isEqualToString:id2], YES);

        check_bool("mv_set_prim_ok", [mv setPrimaryIdentifier:id2], YES);
        check_bool("mv_prim_updated", [[mv primaryIdentifier] isEqualToString:id2], YES);
        check_bool("mv_set_prim_bad", [mv setPrimaryIdentifier:@"no-such-id"], NO);

        check_bool("mv_replace_val", [mv replaceValueAtIndex:1 withValue:@"ada.b@work.example"],
                   YES);
        check_bool("mv_replace_lbl", [mv replaceLabelAtIndex:1 withLabel:kABWorkLabel], YES);
        check_str("mv_after_replace_val", [mv valueAtIndex:1], @"ada.b@work.example");
        check_str("mv_after_replace_lbl", [mv labelAtIndex:1], kABWorkLabel);

        NSUInteger enumCount = 0;
        for (NSString *ident in mv) {
            if ([ident isKindOfClass:[NSString class]]) {
                enumCount++;
            }
        }
        check_int("mv_fast_enum_count", (long)enumCount, 3);

        check_bool("mv_remove_0", [mv removeValueAndLabelAtIndex:0], YES);
        check_int("mv_after_remove_count", (long)[mv count], 2);
        check_bool("mv_remove_prim", [mv removeValueAndLabelAtIndex:1], YES);
        check_bool("mv_prim_fallback", [[mv primaryIdentifier] isEqualToString:id1], YES);

        ABMultiValue *immCopy = [mv copy];
        check_int("mv_copy_count", (long)[immCopy count], 1);
        check_bool("mv_copy_kind", [immCopy isKindOfClass:[ABMultiValue class]], YES);

        ABMutableMultiValue *mvMix = [[ABMutableMultiValue alloc] init];
        [mvMix addValue:@"text" withLabel:kABWorkLabel];
        [mvMix addValue:@42 withLabel:kABHomeLabel];
        check_int("mv_mix_type", (long)[mvMix propertyType], kABErrorInProperty);

        /* 4. ABAddressBook local in-memory store (runs whenever non-nil, i.e. always on EdenOS) */
        ABAddressBook *shared = [ABAddressBook sharedAddressBook];
        if (shared != nil) {
            check_int("ab_store_ran", 1, 1);
            check_bool("ab_shared_singleton", shared == [ABAddressBook sharedAddressBook], YES);

            ABAddressBook *ab = [ABAddressBook addressBook];
            check_bool("ab_fresh_nonnull", ab != nil, YES);
            check_bool("ab_fresh_distinct", ab != shared, YES);
            check_bool("ab_default_cc_nonempty", [[ab defaultCountryCode] length] > 0, YES);
            check_bool("ab_default_order_valid",
                       [ab defaultNameOrdering] == kABFirstNameFirst ||
                           [ab defaultNameOrdering] == kABLastNameFirst,
                       YES);
            check_bool("ab_initial_clean", [ab hasUnsavedChanges], NO);

            /* Record & Person properties */
            check_int("ab_type_first", (long)[ABPerson typeOfProperty:kABFirstNameProperty],
                      kABStringProperty);
            check_int("ab_type_email", (long)[ABPerson typeOfProperty:kABEmailProperty],
                      kABMultiStringProperty);
            check_int("ab_type_groupname", (long)[ABGroup typeOfProperty:kABGroupNameProperty],
                      kABStringProperty);
            NSInteger addedProps = [ABPerson addPropertiesAndTypes:@{
                @"com.edenos.test.CustomTag" : @(kABStringProperty)
            }];
            check_bool("ab_add_custom_prop", addedProps >= 0, YES);
            check_int("ab_type_custom_prop",
                      (long)[ABPerson typeOfProperty:@"com.edenos.test.CustomTag"],
                      kABStringProperty);
            check_bool("ab_properties_contains_first",
                       [[ABPerson properties] containsObject:kABFirstNameProperty], YES);

            ABPerson *p1 = [[ABPerson alloc] initWithAddressBook:ab];
            ABPerson *p2 = [[ABPerson alloc] initWithAddressBook:ab];
            check_bool("ab_p1_uid", [[p1 uniqueId] length] > 0, YES);
            check_bool("ab_p1_ro", [p1 isReadOnly], NO);

            NSError *err = nil;
            check_bool("ab_p1_set_first",
                       [p1 setValue:@"Ada" forProperty:kABFirstNameProperty error:&err], YES);
            check_bool("ab_p1_set_last", [p1 setValue:@"Lovelace" forProperty:kABLastNameProperty],
                       YES);
            check_bool("ab_p1_set_org",
                       [p1 setValue:@"Analytical Engine" forProperty:kABOrganizationProperty], YES);
            check_bool("ab_p1_set_flags",
                       [p1 setValue:@(kABShowAsPerson) forProperty:kABPersonFlags], YES);
            check_bool("ab_p1_set_email", [p1 setValue:mv forProperty:kABEmailProperty], YES);
            check_str("ab_p1_get_first", [p1 valueForProperty:kABFirstNameProperty], @"Ada");
            check_bool("ab_p1_set_nick", [p1 setValue:@"Countess" forProperty:kABNicknameProperty],
                       YES);
            check_bool("ab_p1_rm_nick", [p1 removeValueForProperty:kABNicknameProperty], YES);
            check_bool("ab_p1_nick_nil", [p1 valueForProperty:kABNicknameProperty] == nil, YES);

            check_bool("ab_p2_set_first", [p2 setValue:@"Grace" forProperty:kABFirstNameProperty],
                       YES);
            check_bool("ab_p2_set_last", [p2 setValue:@"Hopper" forProperty:kABLastNameProperty],
                       YES);

            check_bool("ab_add_p1", [ab addRecord:p1 error:&err], YES);
            check_bool("ab_add_p2", [ab addRecord:p2], YES);
            check_int("ab_people_count", (long)[[ab people] count], 2);
            check_bool("ab_lookup_p1", [ab recordForUniqueId:[p1 uniqueId]] == p1, YES);
            check_bool("ab_dirty_after_add", [ab hasUnsavedChanges], YES);

            /* Me */
            [ab setMe:p1];
            check_bool("ab_me_is_p1", [ab me] == p1, YES);

            /* Groups & subgroups (including cycle guard) */
            ABGroup *g1 = [[ABGroup alloc] initWithAddressBook:ab];
            ABGroup *g2 = [[ABGroup alloc] initWithAddressBook:ab];
            check_bool("ab_g1_name", [g1 setValue:@"Pioneers" forProperty:kABGroupNameProperty],
                       YES);
            check_bool("ab_g2_name", [g2 setValue:@"Compilers" forProperty:kABGroupNameProperty],
                       YES);
            check_bool("ab_add_g1", [ab addRecord:g1], YES);
            check_bool("ab_add_g2", [ab addRecord:g2], YES);
            check_int("ab_groups_count", (long)[[ab groups] count], 2);

            check_bool("ab_g1_add_p1", [g1 addMember:p1], YES);
            check_bool("ab_g1_add_p1_dup", [g1 addMember:p1], NO);
            check_bool("ab_g1_add_p2", [g1 addMember:p2], YES);
            check_int("ab_g1_members", (long)[[g1 members] count], 2);
            check_int("ab_p1_parents", (long)[[p1 parentGroups] count], 1);

            check_bool("ab_g1_add_sub_g2", [g1 addSubgroup:g2], YES);
            check_bool("ab_g2_cycle_guard", [g2 addSubgroup:g1], NO);
            check_bool("ab_g1_self_cycle", [g1 addSubgroup:g1], NO);
            check_int("ab_g1_subgroups", (long)[[g1 subgroups] count], 1);
            check_int("ab_g2_parents", (long)[[g2 parentGroups] count], 1);

            check_bool("ab_g1_rm_p2", [g1 removeMember:p2], YES);
            check_int("ab_g1_members_after_rm", (long)[[g1 members] count], 1);
            check_bool("ab_g1_rm_sub_g2", [g1 removeSubgroup:g2], YES);
            check_int("ab_g1_subgroups_after_rm", (long)[[g1 subgroups] count], 0);

            /* Search elements & conjunctions */
            ABSearchElement *seFirst = [ABPerson searchElementForProperty:kABFirstNameProperty
                                                                    label:nil
                                                                      key:nil
                                                                    value:@"ada"
                                                               comparison:kABEqualCaseInsensitive];
            ABSearchElement *seEmail = [ABPerson searchElementForProperty:kABEmailProperty
                                                                    label:kABWorkLabel
                                                                      key:nil
                                                                    value:@"work.example"
                                                               comparison:kABContainsSubString];
            ABSearchElement *seAnd =
                [ABSearchElement searchElementForConjunction:kABSearchAnd
                                                    children:@[ seFirst, seEmail ]];
            ABSearchElement *seGrace = [ABPerson searchElementForProperty:kABLastNameProperty
                                                                    label:nil
                                                                      key:nil
                                                                    value:@"Hop"
                                                               comparison:kABPrefixMatch];
            ABSearchElement *seOr =
                [ABSearchElement searchElementForConjunction:kABSearchOr
                                                    children:@[ seAnd, seGrace ]];

            check_bool("ab_match_and_p1", [seAnd matchesRecord:p1], YES);
            check_bool("ab_match_and_p2", [seAnd matchesRecord:p2], NO);
            check_int("ab_search_and_count", (long)[[ab recordsMatchingSearchElement:seAnd] count],
                      1);
            check_int("ab_search_or_count", (long)[[ab recordsMatchingSearchElement:seOr] count],
                      2);

            /* Save + notification */
            __block BOOL gotNotif = NO;
            id obs = [[NSNotificationCenter defaultCenter]
                addObserverForName:kABDatabaseChangedNotification
                            object:ab
                             queue:nil
                        usingBlock:^(NSNotification *note) {
                            (void)note;
                            gotNotif = YES;
                        }];
            check_bool("ab_save_ok", [ab saveAndReturnError:&err], YES);
            check_bool("ab_clean_after_save", [ab hasUnsavedChanges], NO);
            check_bool("ab_save_notif", gotNotif, YES);
            [[NSNotificationCenter defaultCenter] removeObserver:obs];

            /* Remove record */
            check_bool("ab_rm_p2", [ab removeRecord:p2 error:&err], YES);
            check_int("ab_people_after_rm", (long)[[ab people] count], 1);
            check_bool("ab_lookup_p2_nil", [ab recordForUniqueId:[p2 uniqueId]] == nil, YES);
            check_bool("ab_save_after_rm", [ab save], YES);
        }

        printf("CHECKS=%d\n", gChecks);
        printf("FAILS=%d\n", gFails);
        printf("HB-APP-VLC-ADDRESSBOOK-PROBE-DONE\n");
    }
    return gFails ? 1 : 0;
}
