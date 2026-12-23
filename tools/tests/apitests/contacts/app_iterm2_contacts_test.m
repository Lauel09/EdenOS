/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * macOS-clean differential parity probe for Contacts.framework (APP-ITERM2-CONTACTS-1).
 */

#import <Contacts/Contacts.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *key, BOOL ok, const char *detail) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS %s\n", key, detail);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL %s\n", key, detail);
    }
}

int main(void) {
    @autoreleasepool {
        // 1. Exact key constants & CNErrorDomain
        BOOL keys_ok = [CNContactEmailAddressesKey isEqualToString:@"emailAddresses"] &&
                       [CNContactFamilyNameKey isEqualToString:@"familyName"] &&
                       [CNContactGivenNameKey isEqualToString:@"givenName"] &&
                       [CNContactOrganizationNameKey isEqualToString:@"organizationName"] &&
                       [CNContactPhoneNumbersKey isEqualToString:@"phoneNumbers"] &&
                       [CNContactPostalAddressesKey isEqualToString:@"postalAddresses"] &&
                       [CNErrorDomain isEqualToString:@"CNErrorDomain"];
        record_check("key_constants", keys_ok, "6_keys_and_domain");

        // 2. CNContactFetchRequest defaults and mutability
        NSArray<id<CNKeyDescriptor>> *keys = @[
            CNContactGivenNameKey,
            CNContactFamilyNameKey,
            CNContactEmailAddressesKey,
            CNContactPhoneNumbersKey,
            CNContactPostalAddressesKey,
            CNContactOrganizationNameKey,
        ];
        CNContactFetchRequest *req = [[CNContactFetchRequest alloc] initWithKeysToFetch:keys];
        BOOL req_defaults = (req != nil) && ([req.keysToFetch count] == 6) &&
                            (req.predicate == nil) && (req.unifyResults == YES) &&
                            (req.mutableObjects == NO) && (req.sortOrder == CNContactSortOrderNone);
        record_check("fetch_request_defaults", req_defaults, "unify=1 mutable=0 sort=0 keys=6");

        req.unifyResults = NO;
        req.mutableObjects = YES;
        req.sortOrder = CNContactSortOrderGivenName;
        BOOL req_mutated = (req.unifyResults == NO) && (req.mutableObjects == YES) &&
                           (req.sortOrder == CNContactSortOrderGivenName);
        record_check("fetch_request_mutation", req_mutated, "unify=0 mutable=1 sort=2");

        // 3. CNLabeledValue creation, identifier, copy, and label localization
        CNLabeledValue<NSString *> *lv =
            [CNLabeledValue labeledValueWithLabel:CNLabelWork value:@"alice@example.com"];
        CNLabeledValue<NSString *> *lv2 = [lv labeledValueBySettingLabel:CNLabelHome];
        CNLabeledValue<NSString *> *lv3 = [lv labeledValueBySettingValue:@"bob@example.com"];
        BOOL lv_ok = (lv != nil) && [lv.label isEqualToString:CNLabelWork] &&
                     [lv.value isEqualToString:@"alice@example.com"] &&
                     ([lv.identifier length] > 0) &&
                     [lv2.identifier isEqualToString:lv.identifier] &&
                     [lv2.label isEqualToString:CNLabelHome] &&
                     [lv2.value isEqualToString:@"alice@example.com"] &&
                     [lv3.identifier isEqualToString:lv.identifier] &&
                     [lv3.label isEqualToString:CNLabelWork] &&
                     [lv3.value isEqualToString:@"bob@example.com"];
        record_check("labeled_value_ops", lv_ok, "label_val_id_preserved");

        NSString *locHome = [CNLabeledValue localizedStringForLabel:CNLabelHome];
        NSString *locWork = [CNLabeledValue localizedStringForLabel:CNLabelWork];
        NSString *locCustom = [CNLabeledValue localizedStringForLabel:@"customLabel"];
        BOOL loc_ok = ([locHome length] > 0) && ([locWork length] > 0) &&
                      [locCustom isEqualToString:@"customLabel"];
        record_check("labeled_value_localized", loc_ok, "home_work_custom");

        // 4. CNPhoneNumber & CNMutablePostalAddress
        CNPhoneNumber *phone = [CNPhoneNumber phoneNumberWithStringValue:@"555-0199"];
        CNMutablePostalAddress *addr = [[CNMutablePostalAddress alloc] init];
        addr.street = @"1 Infinite Loop";
        addr.city = @"Cupertino";
        addr.state = @"CA";
        addr.postalCode = @"95014";
        addr.country = @"USA";
        BOOL aux_ok =
            [phone.stringValue isEqualToString:@"555-0199"] &&
            [addr.street isEqualToString:@"1 Infinite Loop"] &&
            [addr.city isEqualToString:@"Cupertino"] && [addr.state isEqualToString:@"CA"] &&
            [addr.postalCode isEqualToString:@"95014"] && [addr.country isEqualToString:@"USA"];
        record_check("phone_and_postal_address", aux_ok, "phone_and_5_addr_fields");

        // 5. CNMutableContact + CNContactFormatter (person, org-only, empty, descriptor)
        CNMutableContact *person = [[CNMutableContact alloc] init];
        person.givenName = @"Jane";
        person.familyName = @"Doe";
        person.organizationName = @"Acme";
        person.emailAddresses = @[ lv ];
        person.phoneNumbers = @[ [CNLabeledValue labeledValueWithLabel:CNLabelHome value:phone] ];
        person.postalAddresses = @[ [CNLabeledValue labeledValueWithLabel:CNLabelWork value:addr] ];

        NSString *fmtPerson =
            [CNContactFormatter stringFromContact:person style:CNContactFormatterStyleFullName];
        CNContactFormatter *formatter = [[CNContactFormatter alloc] init];
        formatter.style = CNContactFormatterStyleFullName;
        NSString *fmtInst = [formatter stringFromContact:person];
        BOOL fmt_person_ok = [fmtPerson isEqualToString:@"Jane Doe"] &&
                             [fmtInst isEqualToString:@"Jane Doe"] &&
                             (formatter.style == CNContactFormatterStyleFullName);
        record_check("formatter_full_name", fmt_person_ok, "Jane_Doe");

        CNMutableContact *orgOnly = [[CNMutableContact alloc] init];
        orgOnly.organizationName = @"Acme Corp";
        NSString *fmtOrg = [CNContactFormatter stringFromContact:orgOnly
                                                           style:CNContactFormatterStyleFullName];
        CNMutableContact *empty = [[CNMutableContact alloc] init];
        NSString *fmtEmpty = [CNContactFormatter stringFromContact:empty
                                                             style:CNContactFormatterStyleFullName];
        BOOL fmt_fallback_ok = [fmtOrg isEqualToString:@"Acme Corp"] && (fmtEmpty == nil);
        record_check("formatter_org_and_empty", fmt_fallback_ok, "org_and_nil");

        id<CNKeyDescriptor> desc =
            [CNContactFormatter descriptorForRequiredKeysForStyle:CNContactFormatterStyleFullName];
        Protocol *keyProto = objc_getProtocol("CNKeyDescriptor");
        BOOL desc_ok = (desc != nil) && (keyProto != nil) && [desc conformsToProtocol:keyProto];
        record_check("formatter_descriptor", desc_ok, "conforms_CNKeyDescriptor");

        // 6. CNContactStore instantiation & authorization status (no TCC prompt on host)
        CNContactStore *store = [[CNContactStore alloc] init];
        CNAuthorizationStatus status =
            [CNContactStore authorizationStatusForEntityType:CNEntityTypeContacts];
        BOOL store_ok =
            (store != nil) && (status >= CNAuthorizationStatusNotDetermined) &&
            (status <= CNAuthorizationStatusAuthorized) &&
            [store respondsToSelector:@selector(requestAccessForEntityType:completionHandler:)] &&
            [store respondsToSelector:@selector(
                                          enumerateContactsWithFetchRequest:error:usingBlock:)] &&
            [store
                respondsToSelector:@selector(unifiedContactsMatchingPredicate:keysToFetch:error:)];
        record_check("contact_store_api", store_ok, "init_auth_and_selectors");

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-ITERM2-CONTACTS-PROBE-DONE\n");
        return g_fails == 0 ? 0 : 1;
    }
}
