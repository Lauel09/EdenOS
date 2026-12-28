/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Issue #183 OpenDirectory parity probe: ODNode/ODRecord/ODQuery C API. */
#import <Foundation/Foundation.h>
#import <OpenDirectory/OpenDirectory.h>
#include <stdio.h>

static const char *cs(CFStringRef s) {
    static char b[4][256];
    static int k;
    char *o = b[k++ & 3];
    if (!s) return "(null)";
    if (!CFStringGetCString(s, o, 256, kCFStringEncodingUTF8)) return "(unprintable)";
    return o;
}

int main(void) {
    @autoreleasepool {
        setbuf(stdout, NULL);
        CFErrorRef err = NULL;
        ODNodeRef node = ODNodeCreateWithName(kCFAllocatorDefault, kODSessionDefault,
                                              CFSTR("/Local/Default"), &err);
        printf("CHECK node_nonnull: %d\n", node != NULL);
        printf("CHECK node_err_null: %d\n", err == NULL);
        if (err) { CFRelease(err); err = NULL; }

        ODNodeRef bad = ODNodeCreateWithName(kCFAllocatorDefault, kODSessionDefault,
                                             CFSTR("/Nope/Nope"), &err);
        printf("CHECK badnode_null: %d\n", bad == NULL);
        printf("CHECK badnode_err_nonnull: %d\n", err != NULL);
        if (err) {
            printf("CHECK badnode_domain: %s\n", cs(CFErrorGetDomain(err)));
            printf("CHECK badnode_code: %ld\n", (long)CFErrorGetCode(err));
            CFRelease(err); err = NULL;
        }
        if (bad) CFRelease(bad);

        ODNodeRef typed = ODNodeCreateWithNodeType(kCFAllocatorDefault, kODSessionDefault,
                                                   kODNodeTypeLocalNodes, &err);
        printf("CHECK typed_nonnull: %d\n", typed != NULL);
        printf("CHECK typed_err_null: %d\n", err == NULL);
        if (err) { CFRelease(err); err = NULL; }
        if (typed) CFRelease(typed);

        if (node) {
            ODRecordRef rec = ODNodeCopyRecord(node, kODRecordTypeUsers, CFSTR("root"), NULL, &err);
            printf("CHECK rec_nonnull: %d\n", rec != NULL);
            printf("CHECK rec_err_null: %d\n", err == NULL);
            if (err) { CFRelease(err); err = NULL; }
            if (rec) {
                printf("CHECK rec_name: %s\n", cs(ODRecordGetRecordName(rec)));
                printf("CHECK rec_type: %s\n", cs(ODRecordGetRecordType(rec)));
                CFArrayRef vals = ODRecordCopyValues(rec, kODAttributeTypeRecordName, &err);
                int has_root = 0;
                if (vals) {
                    for (CFIndex i = 0; i < CFArrayGetCount(vals); i++) {
                        CFStringRef v = (CFStringRef)CFArrayGetValueAtIndex(vals, i);
                        if (v && CFStringCompare(v, CFSTR("root"), 0) == kCFCompareEqualTo) has_root = 1;
                    }
                }
                printf("CHECK vals_nonnull: %d\n", vals != NULL);
                printf("CHECK vals_has_root: %d\n", has_root);
                if (vals) CFRelease(vals);
                if (err) { CFRelease(err); err = NULL; }

                CFDictionaryRef d = ODRecordCopyDetails(rec, NULL, &err);
                printf("CHECK details_nonnull: %d\n", d != NULL);
                printf("CHECK details_has_name: %d\n",
                       d && CFDictionaryGetValue(d, kODAttributeTypeRecordName) != NULL);
                if (d) CFRelease(d);
                if (err) { CFRelease(err); err = NULL; }

                CFStringRef attrs[2] = { (__bridge CFStringRef)kODAttributeTypeUserShell,
                                         (__bridge CFStringRef)kODAttributeTypeUniqueID };
                CFArrayRef al = CFArrayCreate(kCFAllocatorDefault, (const void **)attrs, 2,
                                              &kCFTypeArrayCallBacks);
                CFDictionaryRef d2 = ODRecordCopyDetails(rec, al, &err);
                printf("CHECK details2_count: %ld\n", d2 ? (long)CFDictionaryGetCount(d2) : -1L);
                if (d2) CFRelease(d2);
                if (al) CFRelease(al);
                if (err) { CFRelease(err); err = NULL; }

                bool pw = ODRecordVerifyPassword(rec, CFSTR("__definitely_wrong_pw_183__"), &err);
                printf("CHECK badpw_false: %d\n", pw ? 0 : 1);
                printf("CHECK badpw_err_nonnull: %d\n", err != NULL);
                if (err) {
                    printf("CHECK badpw_code: %ld\n", (long)CFErrorGetCode(err));
                    CFRelease(err); err = NULL;
                }
                CFRelease(rec);
            }

            ODQueryRef q = ODQueryCreateWithNode(kCFAllocatorDefault, node,
                kODRecordTypeUsers, kODAttributeTypeRecordName, kODMatchEqualTo,
                CFSTR("root"), kODAttributeTypeStandardOnly, 0, &err);
            printf("CHECK query_nonnull: %d\n", q != NULL);
            printf("CHECK query_err_null: %d\n", err == NULL);
            if (err) { CFRelease(err); err = NULL; }
            if (q) {
                CFArrayRef res = ODQueryCopyResults(q, false, &err);
                printf("CHECK res_nonnull: %d\n", res != NULL);
                printf("CHECK res_pos: %d\n", res && CFArrayGetCount(res) > 0);
                printf("CHECK res_err_null: %d\n", err == NULL);
                if (res) {
                    if (CFArrayGetCount(res) > 0) {
                        ODRecordRef r0 = (ODRecordRef)CFArrayGetValueAtIndex(res, 0);
                        printf("CHECK res0_name: %s\n", cs(ODRecordGetRecordName(r0)));
                        printf("CHECK res0_type: %s\n", cs(ODRecordGetRecordType(r0)));
                    }
                    CFRelease(res);
                }
                if (err) { CFRelease(err); err = NULL; }
                CFRelease(q);
            }
            CFRelease(node);
        }
        printf("FAILS=0\n");
        printf("BEHISTUN-ISSUE183-OPENDIRECTORY-DONE\n");
    }
    return 0;
}
