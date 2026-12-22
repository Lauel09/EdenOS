// SPDX-License-Identifier: MPL-2.0
//
// opendirectory_query_test.m -- Strictly macOS-clean OpenDirectory API parity test.
// Verifies exported OD constants, ODSession, ODNode (/Local/Default and
// kODNodeTypeLocalNodes), ODQuery, and ODRecord attributes for root and a
// nonexistent user.

#import <Foundation/Foundation.h>
#import <OpenDirectory/OpenDirectory.h>

#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void emit_check_str(const char *key, NSString *val, NSString *expected) {
    const char *s = val ? [val UTF8String] : "(null)";
    g_checks++;
    printf("CHECK %s: %s\n", key, s);
    if (expected != nil && (val == nil || ![val isEqualToString:expected])) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%s expected=%s\n", key, s, [expected UTF8String]);
    }
}

static void emit_check_int(const char *key, long val, long expected) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
    if (val != expected) {
        g_fails++;
        fprintf(stderr, "FAIL %s: got=%ld expected=%ld\n", key, val, expected);
    }
}

int main(void) {
    @autoreleasepool {
        // 1. Constant string values (exact Apple MacOSX.sdk ABI)
        emit_check_str("const_error_domain", ODFrameworkErrorDomain, @"com.apple.OpenDirectory");
        emit_check_str("const_rec_users", kODRecordTypeUsers, @"dsRecTypeStandard:Users");
        emit_check_str("const_rec_groups", kODRecordTypeGroups, @"dsRecTypeStandard:Groups");
        emit_check_str("const_attr_record_name", kODAttributeTypeRecordName,
                       @"dsAttrTypeStandard:RecordName");
        emit_check_str("const_attr_user_shell", kODAttributeTypeUserShell,
                       @"dsAttrTypeStandard:UserShell");
        emit_check_str("const_attr_home_dir", kODAttributeTypeNFSHomeDirectory,
                       @"dsAttrTypeStandard:NFSHomeDirectory");
        emit_check_str("const_attr_uid", kODAttributeTypeUniqueID, @"dsAttrTypeStandard:UniqueID");
        emit_check_str("const_attr_gid", kODAttributeTypePrimaryGroupID,
                       @"dsAttrTypeStandard:PrimaryGroupID");
        emit_check_str("const_attr_full_name", kODAttributeTypeFullName,
                       @"dsAttrTypeStandard:RealName");
        emit_check_str("const_attr_standard_only", kODAttributeTypeStandardOnly,
                       @"dsAttributesStandardAll");
        emit_check_str("const_attr_all_attrs", kODAttributeTypeAllAttributes, @"dsAttributesAll");

        // 2. ODSession.defaultSession
        ODSession *session = [ODSession defaultSession];
        ODSession *session2 = [ODSession defaultSession];
        emit_check_int("session_nonnil", session != nil ? 1 : 0, 1);
        emit_check_int("session_singleton", session == session2 ? 1 : 0, 1);

        // 3. ODNode /Local/Default and kODNodeTypeLocalNodes
        NSError *err = nil;
        ODNode *localNode = [ODNode nodeWithSession:session name:@"/Local/Default" error:&err];
        emit_check_int("node_local_nonnil", localNode != nil ? 1 : 0, 1);
        emit_check_int("node_local_err_nil", err == nil ? 1 : 0, 1);
        emit_check_str("node_local_name", localNode.nodeName, @"/Local/Default");

        err = nil;
        ODNode *typedNode = [ODNode nodeWithSession:session type:kODNodeTypeLocalNodes error:&err];
        emit_check_int("node_typed_nonnil", typedNode != nil ? 1 : 0, 1);
        emit_check_int("node_typed_err_nil", err == nil ? 1 : 0, 1);

        // 4. ODQuery for kODRecordTypeUsers matching "root"
        err = nil;
        ODQuery *q = [ODQuery queryWithNode:localNode
                             forRecordTypes:kODRecordTypeUsers
                                  attribute:kODAttributeTypeRecordName
                                  matchType:kODMatchEqualTo
                                queryValues:@"root"
                           returnAttributes:kODAttributeTypeStandardOnly
                             maximumResults:0
                                      error:&err];
        emit_check_int("query_root_nonnil", q != nil ? 1 : 0, 1);
        emit_check_int("query_root_init_err_nil", err == nil ? 1 : 0, 1);

        err = nil;
        NSArray *results = [q resultsAllowingPartial:NO error:&err];
        emit_check_int("query_root_res_err_nil", err == nil ? 1 : 0, 1);
        emit_check_int("query_root_count", (long)results.count, 1);

        ODRecord *rootRec = results.count > 0 ? results[0] : nil;
        emit_check_int("query_root_is_record", [rootRec isKindOfClass:[ODRecord class]] ? 1 : 0, 1);
        emit_check_str("query_root_rec_name", rootRec.recordName, @"root");
        emit_check_str("query_root_rec_type", rootRec.recordType, kODRecordTypeUsers);

        err = nil;
        NSArray *recNames = [rootRec valuesForAttribute:kODAttributeTypeRecordName error:&err];
        emit_check_int("root_attr_name_has_root", [recNames containsObject:@"root"] ? 1 : 0, 1);

        err = nil;
        NSArray *shells = [rootRec valuesForAttribute:kODAttributeTypeUserShell error:&err];
        NSString *shell =
            [shells.firstObject isKindOfClass:[NSString class]] ? shells.firstObject : nil;
        emit_check_int("root_attr_shell_valid",
                       (shell.length > 0 && [shell hasPrefix:@"/"]) ? 1 : 0, 1);

        err = nil;
        NSArray *uids = [rootRec valuesForAttribute:kODAttributeTypeUniqueID error:&err];
        NSString *uidStr =
            [uids.firstObject isKindOfClass:[NSString class]] ? uids.firstObject : nil;
        emit_check_str("root_attr_uid", uidStr, @"0");

        err = nil;
        NSArray *homes = [rootRec valuesForAttribute:kODAttributeTypeNFSHomeDirectory error:&err];
        NSString *home =
            [homes.firstObject isKindOfClass:[NSString class]] ? homes.firstObject : nil;
        emit_check_int("root_attr_home_valid", (home.length > 0 && [home hasPrefix:@"/"]) ? 1 : 0,
                       1);

        // 5. Direct record lookup via ODNode recordWithRecordType:name:attributes:error:
        err = nil;
        ODRecord *directRoot = [localNode recordWithRecordType:kODRecordTypeUsers
                                                          name:@"root"
                                                    attributes:kODAttributeTypeStandardOnly
                                                         error:&err];
        emit_check_int("direct_root_nonnil", directRoot != nil ? 1 : 0, 1);
        emit_check_str("direct_root_name", directRoot.recordName, @"root");

        // 6. Nonexistent user returns empty result (ODQuery) and nil (direct lookup)
        err = nil;
        ODQuery *qMissing = [ODQuery queryWithNode:localNode
                                    forRecordTypes:kODRecordTypeUsers
                                         attribute:kODAttributeTypeRecordName
                                         matchType:kODMatchEqualTo
                                       queryValues:@"__eden_nonexistent_user_9999__"
                                  returnAttributes:kODAttributeTypeStandardOnly
                                    maximumResults:0
                                             error:&err];
        emit_check_int("query_missing_nonnil", qMissing != nil ? 1 : 0, 1);
        err = nil;
        NSArray *missingRes = [qMissing resultsAllowingPartial:NO error:&err];
        emit_check_int("query_missing_err_nil", err == nil ? 1 : 0, 1);
        emit_check_int("query_missing_count", (long)missingRes.count, 0);

        err = nil;
        ODRecord *missingRec = [localNode recordWithRecordType:kODRecordTypeUsers
                                                          name:@"__eden_nonexistent_user_9999__"
                                                    attributes:kODAttributeTypeStandardOnly
                                                         error:&err];
        emit_check_int("direct_missing_nil", missingRec == nil ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-SUBLIME-OPENDIRECTORY-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
