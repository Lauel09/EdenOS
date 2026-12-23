/*
 * Copyright (c) 2026 EdenOS Contributors
 * SPDX-License-Identifier: MPL-2.0
 *
 * Differential oracle test for APP-FND-OBJC-1:
 * Verifies all 14 ObjC/C Foundation.framework symbols closing iterm2 &
 * coteditor load gaps, matching host macOS check-by-check.
 */

#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int cond) {
    g_checks++;
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    }
}

static NSDecimal decFromStr(NSString *s) {
    return [[NSDecimalNumber decimalNumberWithString:s] decimalValue];
}

static int decEqStr(const NSDecimal *d, NSString *expected) {
    NSString *got = NSDecimalString(d, nil);
    return got != nil && [got isEqualToString:expected];
}

int main(int argc, char **argv) {
    int runGuestExec = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--guest-exec") == 0) {
            runGuestExec = 1;
        }
    }
    @autoreleasepool {
        /* 1. Constant string keys */
        check("const_presentation_intent",
              NSPresentationIntentAttributeName != nil &&
                  [NSPresentationIntentAttributeName isEqualToString:@"NSPresentationIntent"]);
        check("const_download_resume_data",
              NSURLSessionDownloadTaskResumeData != nil &&
                  [NSURLSessionDownloadTaskResumeData
                      isEqualToString:@"NSURLSessionDownloadTaskResumeData"]);

        /* 2. NSHFSTypeCodeFromFileType */
        check("hfs_text", NSHFSTypeCodeFromFileType(@"'TEXT'") == 0x54455854U);
        check("hfs_appl", NSHFSTypeCodeFromFileType(@"'APPL'") == 0x4150504cU);
        check("hfs_abcd", NSHFSTypeCodeFromFileType(@"'abcd'") == 0x61626364U);
        check("hfs_short_invalid", NSHFSTypeCodeFromFileType(@"'a'") == 0U);
        check("hfs_long_invalid", NSHFSTypeCodeFromFileType(@"'abcde'") == 0U);
        check("hfs_unquoted_invalid", NSHFSTypeCodeFromFileType(@"TEXT") == 0U);
        check("hfs_empty_quotes", NSHFSTypeCodeFromFileType(@"''") == 0U);
        check("hfs_empty_str", NSHFSTypeCodeFromFileType(@"") == 0U);
        check("hfs_nil", NSHFSTypeCodeFromFileType(nil) == 0U);

        /* 3. NSDecimalCompare */
        NSDecimal dNaN = [[NSDecimalNumber notANumber] decimalValue];
        NSDecimal dZero = [[NSDecimalNumber zero] decimalValue];
        NSDecimal dOne = decFromStr(@"1");
        NSDecimal dNegOne = decFromStr(@"-1");
        NSDecimal d120 = decFromStr(@"1.20");
        NSDecimal d12 = decFromStr(@"1.2");
        NSDecimal dNeg105 = decFromStr(@"-10.5");
        NSDecimal dNeg25 = decFromStr(@"-2.5");

        check("dec_cmp_nan_nan", NSDecimalCompare(&dNaN, &dNaN) == NSOrderedSame);
        check("dec_cmp_nan_zero", NSDecimalCompare(&dNaN, &dZero) == NSOrderedAscending);
        check("dec_cmp_zero_nan", NSDecimalCompare(&dZero, &dNaN) == NSOrderedDescending);
        check("dec_cmp_nan_neg", NSDecimalCompare(&dNaN, &dNegOne) == NSOrderedAscending);
        check("dec_cmp_neg_nan", NSDecimalCompare(&dNegOne, &dNaN) == NSOrderedDescending);
        check("dec_cmp_eq_scale", NSDecimalCompare(&d120, &d12) == NSOrderedSame);
        check("dec_cmp_pos_neg", NSDecimalCompare(&dOne, &dNegOne) == NSOrderedDescending);
        check("dec_cmp_neg_pos", NSDecimalCompare(&dNegOne, &dOne) == NSOrderedAscending);
        check("dec_cmp_neg_order", NSDecimalCompare(&dNeg105, &dNeg25) == NSOrderedAscending);

        /* 4. NSDecimalRound across all 4 modes, negative/positive scale, NaN, alias */
        NSDecimal d25 = decFromStr(@"2.5");
        NSDecimal d35 = decFromStr(@"3.5");
        NSDecimal dm25 = decFromStr(@"-2.5");
        NSDecimal dm35 = decFromStr(@"-3.5");
        NSDecimal d123456 = decFromStr(@"123.456");
        NSDecimal dm123456 = decFromStr(@"-123.456");
        NSDecimal d125 = decFromStr(@"125");
        NSDecimal d125f = decFromStr(@"1.25");
        NSDecimal dm125f = decFromStr(@"-1.25");
        NSDecimal r;

        NSDecimalRound(&r, &d25, 0, NSRoundPlain);
        check("dec_round_2p5_plain", decEqStr(&r, @"3"));
        NSDecimalRound(&r, &d25, 0, NSRoundDown);
        check("dec_round_2p5_down", decEqStr(&r, @"2"));
        NSDecimalRound(&r, &d25, 0, NSRoundUp);
        check("dec_round_2p5_up", decEqStr(&r, @"3"));
        NSDecimalRound(&r, &d25, 0, NSRoundBankers);
        check("dec_round_2p5_bankers", decEqStr(&r, @"2"));

        NSDecimalRound(&r, &d35, 0, NSRoundBankers);
        check("dec_round_3p5_bankers", decEqStr(&r, @"4"));
        NSDecimalRound(&r, &dm25, 0, NSRoundPlain);
        check("dec_round_m2p5_plain", decEqStr(&r, @"-3"));
        NSDecimalRound(&r, &dm25, 0, NSRoundDown);
        check("dec_round_m2p5_down", decEqStr(&r, @"-3"));
        NSDecimalRound(&r, &dm25, 0, NSRoundUp);
        check("dec_round_m2p5_up", decEqStr(&r, @"-2"));
        NSDecimalRound(&r, &dm25, 0, NSRoundBankers);
        check("dec_round_m2p5_bankers", decEqStr(&r, @"-2"));
        NSDecimalRound(&r, &dm35, 0, NSRoundBankers);
        check("dec_round_m3p5_bankers", decEqStr(&r, @"-4"));

        NSDecimalRound(&r, &d123456, 0, NSRoundUp);
        check("dec_round_123p456_up", decEqStr(&r, @"124"));
        NSDecimalRound(&r, &dm123456, 0, NSRoundDown);
        check("dec_round_m123p456_down", decEqStr(&r, @"-124"));

        NSDecimalRound(&r, &d125, -1, NSRoundPlain);
        check("dec_round_125_neg1_plain", decEqStr(&r, @"130"));
        NSDecimalRound(&r, &d125, -1, NSRoundBankers);
        check("dec_round_125_neg1_bankers", decEqStr(&r, @"120"));
        NSDecimalRound(&r, &d125, -2, NSRoundUp);
        check("dec_round_125_neg2_up", decEqStr(&r, @"200"));
        NSDecimalRound(&r, &d125, -2, NSRoundDown);
        check("dec_round_125_neg2_down", decEqStr(&r, @"100"));

        NSDecimalRound(&r, &d125f, 1, NSRoundBankers);
        check("dec_round_1p25_scale1_bankers", decEqStr(&r, @"1.2"));
        NSDecimalRound(&r, &dm125f, 1, NSRoundBankers);
        check("dec_round_m1p25_scale1_bankers", decEqStr(&r, @"-1.2"));

        NSDecimal inplace = decFromStr(@"1.25");
        NSDecimalRound(&inplace, &inplace, 1, NSRoundPlain);
        check("dec_round_inplace", decEqStr(&inplace, @"1.3"));

        NSDecimalRound(&r, &dNaN, 2, NSRoundPlain);
        check("dec_round_nan", NSDecimalCompare(&r, &dNaN) == NSOrderedSame &&
                                   NSDecimalCompare(&r, &dZero) == NSOrderedAscending);

        NSDecimalRound(&r, &d125f, NSDecimalNoScale, NSRoundPlain);
        check("dec_round_noscale", decEqStr(&r, @"1.25"));

        NSDecimalRound(&r, &dZero, 2, NSRoundUp);
        check("dec_round_zero", NSDecimalCompare(&r, &dZero) == NSOrderedSame);

        /* 5. Class hierarchies */
        check("hier_index_specifier",
              [NSIndexSpecifier isSubclassOfClass:[NSScriptObjectSpecifier class]]);
        check("hier_property_specifier",
              [NSPropertySpecifier isSubclassOfClass:[NSScriptObjectSpecifier class]]);
        check("hier_uniqueid_specifier",
              [NSUniqueIDSpecifier isSubclassOfClass:[NSScriptObjectSpecifier class]]);
        check("hier_suite_registry", [NSScriptSuiteRegistry isSubclassOfClass:[NSObject class]]);
        check("hier_file_version", [NSFileVersion isSubclassOfClass:[NSObject class]]);
        check("hier_metadata_item", [NSMetadataItem isSubclassOfClass:[NSObject class]]);
        check("hier_metadata_query", [NSMetadataQuery isSubclassOfClass:[NSObject class]]);
        check("hier_unix_task", [NSUserUnixTask isSubclassOfClass:[NSUserScriptTask class]]);
        check("hier_applescript_task",
              [NSUserAppleScriptTask isSubclassOfClass:[NSUserScriptTask class]]);

        /* 6. Scripting specifiers & NSScriptSuiteRegistry */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        NSIndexSpecifier *idxSpec =
            [[[NSIndexSpecifier alloc] initWithContainerClassDescription:nil
                                                      containerSpecifier:nil
                                                                     key:@"items"
                                                                   index:2] autorelease];
        NSPropertySpecifier *propSpec =
            [[[NSPropertySpecifier alloc] initWithContainerClassDescription:nil
                                                         containerSpecifier:nil
                                                                        key:@"title"] autorelease];
        NSUniqueIDSpecifier *uidSpec =
            [[[NSUniqueIDSpecifier alloc] initWithContainerClassDescription:nil
                                                         containerSpecifier:nil
                                                                        key:@"sessions"
                                                                   uniqueID:@"s-42"] autorelease];
#pragma clang diagnostic pop
        check("spec_index_props",
              idxSpec != nil && [[idxSpec key] isEqualToString:@"items"] && [idxSpec index] == 2);
        check("spec_prop_props", propSpec != nil && [[propSpec key] isEqualToString:@"title"]);
        check("spec_uid_props", uidSpec != nil && [[uidSpec key] isEqualToString:@"sessions"] &&
                                    [[uidSpec uniqueID] isEqual:@"s-42"]);

        NSScriptSuiteRegistry *reg = [NSScriptSuiteRegistry sharedScriptSuiteRegistry];
        check("suite_registry_shared", reg != nil && [reg suiteNames] != nil);

        /* 7. NSFileVersion */
        NSString *tmpFile =
            [NSString stringWithFormat:@"/tmp/eden_fnd_objc_fv_%d.txt", (int)getpid()];
        [@"hello version" writeToFile:tmpFile
                           atomically:YES
                             encoding:NSUTF8StringEncoding
                                error:nil];
        NSURL *tmpURL = [NSURL fileURLWithPath:tmpFile];
        NSFileVersion *curVer = [NSFileVersion currentVersionOfItemAtURL:tmpURL];
        check("fv_current_exists", curVer != nil && [curVer URL] != nil && ![curVer isConflict] &&
                                       [curVer hasLocalContents] &&
                                       [curVer persistentIdentifier] != nil);
        check("fv_nonexistent_nil",
              [NSFileVersion
                  currentVersionOfItemAtURL:[NSURL fileURLWithPath:@"/tmp/eden_no_such_fv_999"]] ==
                  nil);
        NSArray *conflicts = [NSFileVersion unresolvedConflictVersionsOfItemAtURL:tmpURL];
        check("fv_conflicts_empty", conflicts != nil && [conflicts count] == 0);
        [[NSFileManager defaultManager] removeItemAtPath:tmpFile error:nil];

        /* 8. NSMetadataItem & NSMetadataQuery (privacy-first) */
        NSMetadataItem *badMeta = [[[NSMetadataItem alloc]
            initWithURL:[NSURL fileURLWithPath:@"/tmp/eden_no_such_meta_999"]] autorelease];
        check("meta_item_nonexistent_nil", badMeta == nil);

        NSMetadataQuery *mq = [[[NSMetadataQuery alloc] init] autorelease];
        check("meta_query_init_state", mq != nil && ![mq isStarted] && ![mq isGathering] &&
                                           ![mq isStopped] && [mq resultCount] == 0);
        [mq setSearchScopes:[NSArray arrayWithObject:NSMetadataQueryUserHomeScope]];
        check("meta_query_scopes", [[mq searchScopes] count] == 1);
        [mq disableUpdates];
        [mq enableUpdates];
        [mq stopQuery];
        check("meta_query_stop_idle", ![mq isStarted] && ![mq isStopped]);

        /* 9. NSUserUnixTask & NSUserAppleScriptTask */
        NSError *err = nil;
        NSUserUnixTask *badUnix = [[[NSUserUnixTask alloc]
            initWithURL:[NSURL fileURLWithPath:@"/tmp/eden_no_such_script_999.sh"]
                  error:&err] autorelease];
        check("unix_task_missing_err", badUnix == nil && err != nil &&
                                           [[err domain] isEqualToString:NSCocoaErrorDomain] &&
                                           [err code] == NSFileReadNoSuchFileError);

        NSString *nonExecPath =
            [NSString stringWithFormat:@"/tmp/eden_fnd_nonexec_%d.sh", (int)getpid()];
        [@"#!/bin/sh\necho nope\n" writeToFile:nonExecPath
                                    atomically:YES
                                      encoding:NSUTF8StringEncoding
                                         error:nil];
        [[NSFileManager defaultManager]
            setAttributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:0644]
                                                      forKey:NSFilePosixPermissions]
             ofItemAtPath:nonExecPath
                    error:nil];
        err = nil;
        NSUserUnixTask *nonExecUnix =
            [[[NSUserUnixTask alloc] initWithURL:[NSURL fileURLWithPath:nonExecPath]
                                           error:&err] autorelease];
        check("unix_task_nonexec_err", nonExecUnix == nil && err != nil &&
                                           [[err domain] isEqualToString:NSCocoaErrorDomain] &&
                                           [err code] == NSFileReadCorruptFileError);
        [[NSFileManager defaultManager] removeItemAtPath:nonExecPath error:nil];

        NSString *execPath = [NSString stringWithFormat:@"/tmp/eden_fnd_exec_%d.sh", (int)getpid()];
        [@"#!/bin/sh\nexit 0\n" writeToFile:execPath
                                 atomically:YES
                                   encoding:NSUTF8StringEncoding
                                      error:nil];
        [[NSFileManager defaultManager]
            setAttributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:0755]
                                                      forKey:NSFilePosixPermissions]
             ofItemAtPath:execPath
                    error:nil];
        err = nil;
        NSURL *execURL = [NSURL fileURLWithPath:execPath];
        NSUserUnixTask *okUnix = [[[NSUserUnixTask alloc] initWithURL:execURL
                                                                error:&err] autorelease];
        check("unix_task_valid_init",
              okUnix != nil && err == nil && [[[okUnix scriptURL] path] isEqualToString:execPath]);

        NSPipe *pipe = [NSPipe pipe];
        [okUnix setStandardOutput:[pipe fileHandleForWriting]];
        check("unix_task_stdout_prop", [okUnix standardOutput] == [pipe fileHandleForWriting]);

        /* NSUserAppleScriptTask missing file validation */
        err = nil;
        NSUserAppleScriptTask *badAS = [[[NSUserAppleScriptTask alloc]
            initWithURL:[NSURL fileURLWithPath:@"/tmp/eden_no_such_as_999.scpt"]
                  error:&err] autorelease];
        check("applescript_task_missing_err",
              badAS == nil && err != nil && [[err domain] isEqualToString:NSCocoaErrorDomain] &&
                  [err code] == NSFileReadNoSuchFileError);

        if (runGuestExec) {
            /* Live posix_spawn execution with stdout pipe capture on EdenOS */
            NSString *echoPath =
                [NSString stringWithFormat:@"/tmp/eden_fnd_echo_%d.sh", (int)getpid()];
            [@"#!/bin/sh\necho \"UNIX_OUT=$1\"\n" writeToFile:echoPath
                                                   atomically:YES
                                                     encoding:NSUTF8StringEncoding
                                                        error:nil];
            [[NSFileManager defaultManager]
                setAttributes:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:0755]
                                                          forKey:NSFilePosixPermissions]
                 ofItemAtPath:echoPath
                        error:nil];
            err = nil;
            NSUserUnixTask *echoTask =
                [[[NSUserUnixTask alloc] initWithURL:[NSURL fileURLWithPath:echoPath]
                                               error:&err] autorelease];
            NSPipe *outPipe = [NSPipe pipe];
            [echoTask setStandardOutput:[outPipe fileHandleForWriting]];
            dispatch_semaphore_t sem = dispatch_semaphore_create(0);
            __block BOOL called = NO;
            __block NSError *runErr = nil;
            [echoTask executeWithArguments:[NSArray arrayWithObject:@"eden_ok"]
                         completionHandler:^(NSError *e) {
                             runErr = [e retain];
                             called = YES;
                             dispatch_semaphore_signal(sem);
                         }];
            long waitRC = dispatch_semaphore_wait(
                sem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(10 * NSEC_PER_SEC)));
            [[outPipe fileHandleForWriting] closeFile];
            NSData *outData = [[outPipe fileHandleForReading] readDataToEndOfFile];
            NSString *outStr = [[[NSString alloc] initWithData:outData
                                                      encoding:NSUTF8StringEncoding] autorelease];
            if (waitRC != 0 || !called || runErr != nil ||
                ![outStr isEqualToString:@"UNIX_OUT=eden_ok\n"]) {
                printf("GUEST_CHECK unix_task_spawn FAIL wait=%ld called=%d err=%p out=[%s]\n",
                       waitRC, (int)called, (void *)runErr,
                       outStr ? [outStr UTF8String] : "(null)");
                g_fails++;
            } else {
                printf("GUEST_CHECK unix_task_spawn PASS\n");
            }
            [runErr release];
            [[NSFileManager defaultManager] removeItemAtPath:echoPath error:nil];

            /* NSUserAppleScriptTask clean error callback when osascript is absent */
            NSString *scptPath =
                [NSString stringWithFormat:@"/tmp/eden_fnd_as_%d.scpt", (int)getpid()];
            [@"return 1\n" writeToFile:scptPath
                            atomically:YES
                              encoding:NSUTF8StringEncoding
                                 error:nil];
            err = nil;
            NSUserAppleScriptTask *okAS =
                [[[NSUserAppleScriptTask alloc] initWithURL:[NSURL fileURLWithPath:scptPath]
                                                      error:&err] autorelease];
            dispatch_semaphore_t asSem = dispatch_semaphore_create(0);
            __block BOOL asCalled = NO;
            __block NSError *asErr = nil;
            [okAS executeWithAppleEvent:nil
                      completionHandler:^(NSAppleEventDescriptor *res, NSError *e) {
                          (void)res;
                          asErr = [e retain];
                          asCalled = YES;
                          dispatch_semaphore_signal(asSem);
                      }];
            long asWait = dispatch_semaphore_wait(
                asSem, dispatch_time(DISPATCH_TIME_NOW, (int64_t)(10 * NSEC_PER_SEC)));
            if (okAS == nil || err != nil || asWait != 0 || !asCalled || asErr == nil ||
                ![[asErr domain] isEqualToString:NSCocoaErrorDomain] ||
                [asErr code] != NSFeatureUnsupportedError) {
                printf("GUEST_CHECK applescript_no_osascript FAIL\n");
                g_fails++;
            } else {
                printf("GUEST_CHECK applescript_no_osascript PASS\n");
            }
            [asErr release];
            [[NSFileManager defaultManager] removeItemAtPath:scptPath error:nil];
        }

        [[NSFileManager defaultManager] removeItemAtPath:execPath error:nil];
    }

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-FND-OBJC-1-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
