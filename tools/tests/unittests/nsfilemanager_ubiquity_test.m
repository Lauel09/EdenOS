/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsfilemanager_ubiquity_test.m — FND-NSFILEMANAGER-UBIQUITY differential unit test
 * Found by ticket APP-COTEDITOR-4.
 *
 * Verifies macOS parity for -[NSFileManager ubiquityIdentityToken] in a
 * non-entitled process (including concrete subclass inheritance via
 * [NSFileManager defaultManager] and [[NSFileManager alloc] init]).
 */

#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        NSFileManager *fm = [NSFileManager defaultManager];
        check_bool("defaultManager_non_nil", fm != nil);
        check_bool("instancesRespond_ubiquityIdentityToken",
                   [NSFileManager instancesRespondToSelector:@selector(ubiquityIdentityToken)]);
        check_bool("defaultManager_responds_ubiquityIdentityToken",
                   [fm respondsToSelector:@selector(ubiquityIdentityToken)]);

        id token = nil;
        BOOL threw = NO;
        @try {
            token = [fm ubiquityIdentityToken];
        } @catch (NSException *ex) {
            threw = YES;
            fprintf(stderr, "EXCEPTION %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
        }
        check_bool("defaultManager_call_no_exception", !threw);
        check_bool("defaultManager_token_is_nil", !threw && token == nil);

        NSFileManager *fresh = [[NSFileManager alloc] init];
        check_bool("fresh_non_nil", fresh != nil);
        check_bool("fresh_responds_ubiquityIdentityToken",
                   [fresh respondsToSelector:@selector(ubiquityIdentityToken)]);

        id freshToken = nil;
        BOOL freshThrew = NO;
        @try {
            freshToken = [fresh ubiquityIdentityToken];
        } @catch (NSException *ex) {
            freshThrew = YES;
            fprintf(stderr, "EXCEPTION %s: %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]);
        }
        check_bool("fresh_call_no_exception", !freshThrew);
        check_bool("fresh_token_is_nil", !freshThrew && freshToken == nil);

        check_bool("responds_isUbiquitousItemAtURL",
                   [fm respondsToSelector:@selector(isUbiquitousItemAtURL:)]);
        check_bool("tmp_not_ubiquitous",
                   ![fm isUbiquitousItemAtURL:[NSURL fileURLWithPath:@"/tmp"]]);

        NSString *immPath = [NSString stringWithFormat:@"/tmp/eden-fm-immutable-%d", (int)getpid()];
        [fm removeItemAtPath:immPath error:nil];
        check_bool("immutable_file_created", [fm createFileAtPath:immPath
                                                         contents:[NSData data]
                                                       attributes:nil]);
        check_bool("immutable_set_ok",
                   [fm setAttributes:@{NSFileImmutable : [NSNumber numberWithBool:YES]}
                        ofItemAtPath:immPath
                               error:NULL]);
        NSDictionary *immAttrs = [fm attributesOfItemAtPath:immPath error:nil];
        check_bool("immutable_attribute_reads_yes",
                   [[immAttrs objectForKey:NSFileImmutable] boolValue]);
        check_bool("immutable_clear_ok",
                   [fm setAttributes:@{NSFileImmutable : [NSNumber numberWithBool:NO]}
                        ofItemAtPath:immPath
                               error:NULL]);
        immAttrs = [fm attributesOfItemAtPath:immPath error:nil];
        check_bool("immutable_attribute_reads_no",
                   ![[immAttrs objectForKey:NSFileImmutable] boolValue]);
        [fm removeItemAtPath:immPath error:nil];

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("FND-NSFILEMANAGER-UBIQUITY-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
